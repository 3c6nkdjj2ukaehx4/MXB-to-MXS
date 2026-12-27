// The sky. MX Bikes draws a dome model (and a ring around the horizon) named by the track's .amb;
// MX Simulator draws a box of five pictures. The pictures are made by looking at the models from
// the middle, one pixel at a time.
#pragma once

#include <array>
#include <iostream>
#include <thread>

#include "config.hpp"
#include "map.hpp"

// ---------------------------------------------------------------- the models shipped with MX Bikes

// One file out of a zip archive (MX Bikes .pkz files that are not locked). Empty if it is not there.
inline std::vector<uint8_t> unzipEntry(const fs::path& archive, const std::string& wanted)
{
    std::ifstream in(archive, std::ios::binary);
    if (!in) return {};
    const uint64_t size = fs::file_size(archive);
    auto read = [&](uint64_t at, size_t count) {
        std::vector<uint8_t> out(at + count <= size ? count : 0);
        in.seekg(static_cast<std::streamoff>(at));
        if (!out.empty()) in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
        return out;
    };
    auto u16 = [](const uint8_t* p) { return static_cast<uint32_t>(p[0] | p[1] << 8); };
    auto u32 = [&u16](const uint8_t* p) { return u16(p) | u16(p + 2) << 16; };

    // The end record lies within the last 64 KB and points at the list of files.
    const size_t tailSize = static_cast<size_t>(std::min<uint64_t>(size, 65557));
    const auto tail = read(size - tailSize, tailSize);
    if (tail.size() < 22) return {};
    size_t end = tail.size() - 22;
    while (u32(&tail[end]) != 0x06054b50) {
        if (end == 0) return {};
        --end;
    }
    const auto list = read(u32(&tail[end + 16]), u32(&tail[end + 12]));
    for (size_t p = 0; p + 46 <= list.size() && u32(&list[p]) == 0x02014b50;) {
        const uint32_t method = u16(&list[p + 10]), packed = u32(&list[p + 20]), unpacked = u32(&list[p + 24]);
        const size_t nameLength = u16(&list[p + 28]);
        if (p + 46 + nameLength > list.size()) break;
        const std::string name(reinterpret_cast<const char*>(&list[p + 46]), nameLength);
        if (name == wanted && !(u16(&list[p + 8]) & 1)) { // never an encrypted entry
            const uint64_t local = u32(&list[p + 42]);
            const auto header = read(local, 30);
            if (header.size() != 30) return {};
            auto data = read(local + 30 + u16(&header[26]) + u16(&header[28]), packed);
            if (method == 0) return data;
            if (method != 8) return {};
            unsigned char* out = nullptr;
            size_t outSize = 0;
            const unsigned error = lodepng_inflate(&out, &outSize, data.data(), data.size(), &lodepng_default_decompress_settings);
            std::vector<uint8_t> result;
            if (!error && outSize == unpacked) result.assign(out, out + outSize);
            free(out);
            return result;
        }
        p += 46 + nameLength + u16(&list[p + 30]) + u16(&list[p + 32]);
    }
    return {};
}

inline bool isMxBikesProgram(const fs::path& folder)
{
    std::error_code error;
    return fs::is_regular_file(folder / "tracks.pkz", error);
}

// MX Bikes' program folder: looked for in the Steam libraries, else asked for once. Empty to skip.
inline fs::path findMxBikesProgram()
{
    const fs::path store = exeFolder() / "mxbikes_game_dir.txt";
    if (fs::is_regular_file(store)) {
        const std::string saved = readText(store);
        const fs::path folder = fs::u8path(saved.substr(0, saved.find('\n')));
        if (isMxBikesProgram(folder)) return folder;
    }

    wchar_t value[1024] = {};
    DWORD bytes = sizeof(value);
    std::vector<fs::path> libraries{"C:\\Program Files (x86)\\Steam"};
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, value, &bytes) == ERROR_SUCCESS)
        libraries.emplace_back(value);
    for (size_t i = 0, known = libraries.size(); i < known; ++i) {
        const fs::path list = libraries[i] / "steamapps" / "libraryfolders.vdf";
        if (!fs::is_regular_file(list)) continue;
        std::istringstream in(readText(list));
        std::string line;
        while (std::getline(in, line)) {
            // "path"    "D:\\SteamLibrary"
            const size_t key = line.find("\"path\"");
            if (key == std::string::npos) continue;
            const size_t a = line.find('"', key + 6), b = line.rfind('"');
            if (a == std::string::npos || b <= a) continue;
            std::string path = line.substr(a + 1, b - a - 1);
            for (size_t at = path.find("\\\\"); at != std::string::npos; at = path.find("\\\\", at + 1)) path.erase(at, 1);
            libraries.push_back(fs::u8path(path));
        }
    }
    for (const fs::path& library : libraries)
        if (isMxBikesProgram(library / "steamapps" / "common" / "MX Bikes")) return library / "steamapps" / "common" / "MX Bikes";

    std::cout << "Where is MX Bikes installed? This track uses one of its skies. Press Enter to skip.\n> " << std::flush;
    std::string answer;
    if (!readLine(answer) || answer.empty() || !isMxBikesProgram(fs::u8path(answer))) return {};
    writeText(store, answer);
    return fs::u8path(answer);
}

// ---------------------------------------------------------------- .edf models

// A sky model seen from the origin: x east, y up, z north.
class SkyModel {
public:
    bool empty() const { return triangles_.empty(); }
    int pictureWidth() const { return width_; }

    // "EDF\0", a bounding box, materials, vertex arrays (72 bytes per vertex: positions, then texture
    // coordinates, ...), triangles, the object with its matrix, and the pictures.
    static SkyModel read(const std::vector<uint8_t>& file)
    {
        SkyModel model;
        const uint64_t size = file.size();
        auto u32 = [&](uint64_t at) {
            uint32_t v = 0;
            if (at + 4 <= size) std::memcpy(&v, &file[static_cast<size_t>(at)], 4);
            return v;
        };
        auto f32 = [&](uint64_t at) {
            float v = 0;
            if (at + 4 <= size) std::memcpy(&v, &file[static_cast<size_t>(at)], 4);
            return v;
        };
        if (size < 100 || std::memcmp(file.data(), "EDF\0", 4) != 0) return model;
        const uint64_t counts = 32 + 56ull * u32(28);
        const uint64_t vertices = u32(counts), positions = counts + 4, uvs = positions + 12 * vertices;
        const uint64_t triangleCount = positions + 72 * vertices;
        if (triangleCount + 4 > size) return model;
        const uint64_t triangles = u32(triangleCount), object = triangleCount + 4 + 12 * triangles;
        // Object count, then name[100], a parent number and a 4x4 row matrix.
        if (!triangles || triangles > 100000 || object + 4 + 104 + 64 > size) return model;
        float m[12];
        for (int i = 0; i < 12; ++i) m[i] = f32(object + 4 + 104 + 4 * i);

        for (uint64_t t = 0; t < triangles; ++t) {
            Triangle triangle{};
            for (int k = 0; k < 3; ++k) {
                const uint32_t v = u32(triangleCount + 4 + 12 * t + 4 * k);
                if (v >= vertices) return SkyModel();
                const float p[3] = {f32(positions + 12ull * v), f32(positions + 12ull * v + 4), f32(positions + 12ull * v + 8)};
                for (int i = 0; i < 3; ++i) triangle.p[k][i] = m[4 * i] * p[0] + m[4 * i + 1] * p[1] + m[4 * i + 2] * p[2] + m[4 * i + 3];
                triangle.uv[k][0] = f32(uvs + 8ull * v);
                triangle.uv[k][1] = f32(uvs + 8ull * v + 4);
            }
            model.triangles_.push_back(triangle);
        }

        // The first picture: name[100], flags, width, height, hash, frame count, size, format, ...
        for (uint64_t at = object + 4; at + 144 <= size; ++at) {
            const uint32_t w = u32(at + 104), h = u32(at + 108), packed = u32(at + 132), format = u32(at + 136);
            const bool powers = w >= 4 && w <= 16384 && h >= 1 && h <= 16384 && !(w & (w - 1)) && !(h & (h - 1));
            if (!file[static_cast<size_t>(at)] || !powers || u32(at + 128) || packed <= 8 || at + 136 + packed > size || format > 1) continue;
            const int channels = format == 0 ? 4 : 3;
            unsigned char* out = nullptr;
            size_t outSize = 0;
            const unsigned error = lodepng_inflate(&out, &outSize, &file[static_cast<size_t>(at + 144)], packed - 8,
                                                   &lodepng_default_decompress_settings);
            if (!error && outSize >= static_cast<size_t>(w) * h * channels) {
                model.pixels_.assign(out, out + static_cast<size_t>(w) * h * channels);
                model.width_ = static_cast<int>(w);
                model.height_ = static_cast<int>(h);
                model.channels_ = channels;
            }
            free(out);
            if (model.width_) break;
        }
        if (!model.width_) model.triangles_.clear();
        return model;
    }

    // The colour (RGBA) seen along `d`. False if the model is not there.
    bool look(const double d[3], double out[4]) const
    {
        double nearest = 1e300, u = 0, v = 0;
        for (const Triangle& t : triangles_) {
            const double e1[3] = {t.p[1][0] - t.p[0][0], t.p[1][1] - t.p[0][1], t.p[1][2] - t.p[0][2]};
            const double e2[3] = {t.p[2][0] - t.p[0][0], t.p[2][1] - t.p[0][1], t.p[2][2] - t.p[0][2]};
            const double p[3] = {d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0]};
            const double det = e1[0] * p[0] + e1[1] * p[1] + e1[2] * p[2];
            if (std::fabs(det) < 1e-12) continue;
            const double s[3] = {-t.p[0][0], -t.p[0][1], -t.p[0][2]};
            const double a = (s[0] * p[0] + s[1] * p[1] + s[2] * p[2]) / det;
            if (a < -1e-6 || a > 1 + 1e-6) continue;
            const double q[3] = {s[1] * e1[2] - s[2] * e1[1], s[2] * e1[0] - s[0] * e1[2], s[0] * e1[1] - s[1] * e1[0]};
            const double b = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) / det;
            if (b < -1e-6 || a + b > 1 + 1e-6) continue;
            const double distance = (e2[0] * q[0] + e2[1] * q[1] + e2[2] * q[2]) / det;
            if (distance <= 0 || distance >= nearest) continue;
            nearest = distance;
            u = t.uv[0][0] * (1 - a - b) + t.uv[1][0] * a + t.uv[2][0] * b;
            v = t.uv[0][1] * (1 - a - b) + t.uv[1][1] * a + t.uv[2][1] * b;
        }
        if (nearest == 1e300) return false;

        // Bilinear; the picture wraps sideways. Rows are stored bottom-up, as v counts them.
        const double x = (u - std::floor(u)) * width_ - 0.5, y = std::clamp(v * height_ - 0.5, 0.0, height_ - 1.0);
        const int x0 = static_cast<int>(std::floor(x)), y0 = static_cast<int>(y), y1 = std::min(y0 + 1, height_ - 1);
        const double tx = x - x0, ty = y - y0;
        for (int c = 0; c < 4; ++c) {
            auto at = [&](int px, int py) {
                if (c >= channels_) return 255.0;
                px = (px + width_) % width_;
                return static_cast<double>(pixels_[(static_cast<size_t>(py) * width_ + px) * channels_ + c]);
            };
            out[c] = (at(x0, y0) * (1 - tx) + at(x0 + 1, y0) * tx) * (1 - ty) + (at(x0, y1) * (1 - tx) + at(x0 + 1, y1) * tx) * ty;
        }
        return true;
    }

private:
    struct Triangle {
        double p[3][3];
        double uv[3][2];
    };
    std::vector<Triangle> triangles_;
    std::vector<uint8_t> pixels_;
    int width_ = 0, height_ = 0, channels_ = 4;
};

// ---------------------------------------------------------------- the sky box

// Writes the five pictures into <track>/skybox and returns the lines for the "lighting" file, or
// nothing if the track's sky cannot be found. `quality` is the largest scenery texture side (0: source).
inline std::string writeSkyBox(const fs::path& source, const Block& amb, const fs::path& track, const std::string& name, int quality)
{
    const Block* clear = amb.block("clear");
    std::string skyName = clear ? clear->text("sky") : "";
    const std::string ringName = amb.text("background");
    const double turn = rad(clear ? clear->number("sky_rot") : 0);

    fs::path game;
    bool looked = false;
    // A name starting with "*" is one of the game's shared skies; others belong to the track.
    auto load = [&](std::string file) {
        if (file.empty()) return SkyModel();
        const bool shared = file.front() == '*';
        if (shared) file.erase(0, 1);
        const fs::path own = source / fs::u8path(file).filename();
        if (!shared && fs::is_regular_file(own)) return SkyModel::read(readBytes(own));
        if (!looked) game = findMxBikesProgram(), looked = true;
        if (game.empty()) return SkyModel();
        const auto data = shared ? unzipEntry(game / "misc.pkz", "misc/skies/" + file)
                                 : unzipEntry(game / "tracks.pkz", "tracks/enduro/enduro/" + file);
        return SkyModel::read(data);
    };
    const SkyModel dome = load(skyName.empty() ? "*clearsky.edf" : skyName), ring = load(ringName);
    if (dome.empty()) {
        std::cout << "Sky: the track's sky model was not found, so the game's default sky is used\n";
        return "";
    }

    int size = 512;
    const int wanted = quality ? std::min(quality, 2048) : 2048;
    while (size * 2 <= wanted && size * 4 < dome.pictureWidth() * 2) size *= 2;
    if (quality == 512) size = 512;

    fs::create_directories(track / "skybox");
    std::string lines;
    const char* const sides[5] = {"n", "e", "s", "w", "u"};
    for (int side = 0; side < 5; ++side) {
        Image image(size, size, 3);
        auto rows = [&](int first, int step) {
            for (int y = first; y < size; y += step)
                for (int x = 0; x < size; ++x) {
                    // Where this pixel of MX Simulator's box lies (x east, y up, z south).
                    const double u = (x + 0.5) / size * 2 - 1, v = (y + 0.5) / size * 2 - 1;
                    const double box[5][3] = {{u, -v, -1}, {1, -v, u}, {-u, -v, 1}, {-1, -v, -u}, {u, 1, -v}};
                    const double* b = box[side];
                    // The same direction in MX Bikes (z north), turned by the track's sky_rot.
                    double d[3] = {b[0] * std::cos(turn) + b[2] * std::sin(turn), b[1], b[0] * std::sin(turn) - b[2] * std::cos(turn)};

                    double colour[4] = {0, 0, 0, 255};
                    if (!dome.look(d, colour)) {
                        // Below the dome: carry its lowest colour down.
                        const double level = std::hypot(d[0], d[2]);
                        const double horizon[3] = {d[0] / level, 0.01, d[2] / level};
                        dome.look(horizon, colour);
                    }
                    double front[4];
                    if (ring.look(d, front))
                        for (int c = 0; c < 3; ++c) colour[c] += (front[c] - colour[c]) * front[3] / 255.0;
                    uint8_t* out = image.at(x, y);
                    for (int c = 0; c < 3; ++c) out[c] = static_cast<uint8_t>(std::clamp(colour[c] + 0.5, 0.0, 255.0));
                }
        };
        const int workers = static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
        std::vector<std::thread> threads;
        for (int i = 1; i < workers; ++i) threads.emplace_back(rows, i, workers);
        rows(0, workers);
        for (std::thread& t : threads) t.join();

        const std::string file = std::string("sky_") + sides[side] + ".png";
        writePng(track / "skybox" / file, image);
        lines += std::string("sky_") + sides[side] + " @" + name + "/skybox/" + file + "\n";
    }
    std::cout << "Sky: 5 pictures, " << size << " pixels\n";
    return lines;
}
