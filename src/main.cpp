// mxb2mxs: convert an unpacked MX Bikes track folder into an MX Simulator track folder.
#include <iostream>

#include "common.hpp"
#include "config.hpp"
#include "mxb.hpp"
#include "scenery.hpp"
#include "sky.hpp"

namespace {

// Ground types written to the MX Simulator tilemap, in texturelist / tileinfo order.
enum Tile : uint8_t { Dirt = 0, Grass = 1, Sand = 2, Gravel = 3, TileCount };

struct TileStyle {
    const char* file;
    int r, g, b;
    double grip;
};
const TileStyle TILES[TileCount] = {
    {"dirt.ppm", 146, 108, 72, 1.0},
    {"grass.ppm", 86, 120, 56, 0.9},
    {"sand.ppm", 196, 168, 112, 1.1},
    {"gravel.ppm", 132, 126, 118, 0.95},
};

// Material ids as written by PiBoSo's TerrainEd.
Tile tileForMaterial(uint32_t id)
{
    switch (id) {
    case 4: return Grass;
    case 5: return Sand;
    case 12: return Gravel;
    default: return Dirt; // soil (7), soft soil (10), compact soil (11)
    }
}
constexpr uint32_t SURFACE_OFF_TRACK = 4;

struct Gate {
    double width = 0; // feet
    double x = 0, z = 0, dx = 0, dz = 0;
};

std::string format(const char* pattern, double a, double b, double c)
{
    char buffer[256];
    std::snprintf(buffer, sizeof(buffer), pattern, a, b, c);
    return buffer;
}

// How much of the source picture detail to keep. Meshes and terrain heights are the same in all.
struct Quality {
    const char* name;
    int texture; // largest scenery texture side, 0: as in the source
    int ground;  // pixels across the painted ground, a multiple of 1024
};
// 8192 matches the finest paint mask TerrainEd stores.
const Quality QUALITIES[] = {{"original", 0, 8192}, {"high", 2048, 4096}, {"medium", 1024, 4096}, {"low", 512, 2048}};

// Accepts a number from the menu or a name; an empty answer means the first entry.
const Quality* findQuality(std::string answer)
{
    answer = lower(trim(answer));
    if (answer.empty()) return &QUALITIES[0];
    int number = 1;
    for (const Quality& q : QUALITIES)
        if (answer == q.name || answer == std::to_string(number++)) return &q;
    return nullptr;
}

const Quality& askQuality()
{
    std::cout << "Quality:\n"
                 "  1) original  textures as the track has them, sharpest ground (default)\n"
                 "  2) high      textures up to 2048\n"
                 "  3) medium    textures up to 1024\n"
                 "  4) low       textures up to 512, soft ground\n";
    std::string answer;
    for (;;) {
        std::cout << "Choose 1-4 [1]: " << std::flush;
        if (!readLine(answer)) return QUALITIES[0]; // no keyboard input
        if (const Quality* q = findQuality(answer)) return *q;
    }
}

class Converter {
public:
    Converter(const fs::path& source, const fs::path& outputRoot, const std::string& requestedName, const Quality& quality)
        : quality_(quality)
    {
        if (!fs::is_directory(source))
            fail("expected an unpacked track folder (protected or packaged .pkz tracks are not supported)");
        for (const auto& entry : fs::directory_iterator(source)) {
            std::string ext = lower(entry.path().extension().string());
            if (ext == ".trh") trh_ = entry.path();
            if (ext == ".rdf") rdf_ = entry.path();
            if (ext == ".ini" && lower(entry.path().filename().string()) != "params.ini") ini_ = entry.path();
            if (ext == ".amb") amb_ = entry.path();
            if (ext == ".map") map_ = entry.path();
        }
        if (trh_.empty()) fail("no .trh file in " + source.string());
        name_ = safeName(requestedName.empty() ? trh_.stem().string() : requestedName);
        out_ = outputRoot / name_;
    }

    void run()
    {
        std::cout << "Reading " << trh_.filename().string() << "\n";
        terrain_ = readTrh(trh_);
        if (!rdf_.empty()) race_ = parseConfig(readText(rdf_));
        if (fs::exists(out_ / "terrain.hf")) std::cout << "Overwriting " << out_.string() << "\n";
        fs::create_directories(out_ / "tile");
        if (!map_.empty()) {
            std::cout << "Reading " << map_.filename().string() << "\n";
            scene_ = std::make_unique<MapFile>(MapReader::read(map_));
        } else {
            std::cout << "No .map file: converting without scenery or ground textures\n";
        }

        writeTerrain();
        writeGround();
        writeGates();
        writeExtras();
        writeDecals();
        writeScenery();

        std::cout << "Wrote " << out_.string() << "\n";
    }

private:
    // MX Simulator: feet, x = image column, z = image row (north is up, z grows southwards).
    double toFeetX(double x) const { return x * FEET_PER_METRE; }
    double toFeetZ(double z) const { return (extent_ - z) * FEET_PER_METRE; }

    void writeTerrain()
    {
        const Height16& in = terrain_.heights;
        // MX Simulator needs a square grid of 2^(n+1)+1 samples.
        int exponent = 6;
        while ((1 << exponent) + 1 < std::max(in.width, in.height) && exponent < 13) ++exponent;
        const int size = (1 << exponent) + 1;
        extent_ = std::max(terrain_.sizeX, terrain_.sizeZ);

        Height16 out{size, size, std::vector<uint16_t>(static_cast<size_t>(size) * size)};
        if (in.width == size && in.height == size && terrain_.sizeX == terrain_.sizeZ) {
            out = in;
        } else {
            std::cout << "Resampling " << in.width << "x" << in.height << " to " << size << "x" << size << "\n";
            for (int row = 0; row < size; ++row)
                for (int col = 0; col < size; ++col) {
                    double x = extent_ * col / (size - 1);
                    double z = extent_ * (size - 1 - row) / (size - 1);
                    double fx = std::clamp(x / terrain_.sizeX * (in.width - 1), 0.0, in.width - 1.0);
                    double fy = std::clamp((1 - z / terrain_.sizeZ) * (in.height - 1), 0.0, in.height - 1.0);
                    int x0 = static_cast<int>(fx), y0 = static_cast<int>(fy);
                    int x1 = std::min(x0 + 1, in.width - 1), y1 = std::min(y0 + 1, in.height - 1);
                    double tx = fx - x0, ty = fy - y0;
                    double v = (in.at(x0, y0) * (1 - tx) + in.at(x1, y0) * tx) * (1 - ty)
                             + (in.at(x0, y1) * (1 - tx) + in.at(x1, y1) * tx) * ty;
                    out.at(col, row) = static_cast<uint16_t>(std::lround(v));
                }
        }
        writePng16(out_ / "terrain.png", out);

        const double spacing = extent_ / (size - 1) * FEET_PER_METRE;
        writeText(out_ / "terrain.hf",
                  std::to_string(exponent - 1) + " " + format("%.6f %.6f %.6f", spacing, 0.0, terrain_.heightScale * FEET_PER_METRE));
        heights_ = std::move(out);
        spacingFeet_ = spacing;
        std::cout << "Terrain: " << size << "x" << size << ", " << extent_ << " m wide, " << terrain_.heightScale << " m of height\n";
    }

    // Dirt thrown up by the rear wheel, using the particle image built into the game.
    static std::string roost(const TileStyle& style)
    {
        return "roost texture=@roost.png count=4 size=0.5 grow=3.0 drag=2.0 slip_threshold=2.0 slow_speed=0.0 fast_speed=64.0 "
               "slow_angle=1.2 fast_angle=0.2 r=" + std::to_string(style.r) + " g=" + std::to_string(style.g) + " b="
               + std::to_string(style.b) + " a=255 fade_a=-256\n";
    }

    void writeGround()
    {
        constexpr int SIZE = 1024;
        std::vector<uint8_t> tilemap(SIZE * SIZE, Dirt);
        // Grass goes off the track. Some creators paint the "off" mask over the track itself,
        // so check which side of it the race line is on.
        const Mask* off = nullptr;
        for (const Mask& s : terrain_.surfaces)
            if (s.id == SURFACE_OFF_TRACK && !s.data.empty()) off = &s;
        bool offMarksTrack = false;
        if (off && !terrain_.centerlines.empty()) {
            const Centerline& line = terrain_.centerlines[0];
            int inside = 0;
            for (int i = 0; i < 200; ++i) {
                Vec2 p = line.at(line.length() * i / 200).position;
                inside += off->covers(p.x / terrain_.sizeX, p.z / terrain_.sizeZ);
            }
            offMarksTrack = inside > 100;
        }
        for (int row = 0; row < SIZE; ++row)
            for (int col = 0; col < SIZE; ++col) {
                double u = (col + 0.5) / SIZE * extent_ / terrain_.sizeX;
                double v = (1 - (row + 0.5) / SIZE) * extent_ / terrain_.sizeZ;
                Tile tile = Dirt;
                for (const Mask& m : terrain_.materials)
                    if (m.data.empty() || m.covers(u, v)) tile = tileForMaterial(m.id);
                if (off && tile == Dirt && off->covers(u, v) != offMarksTrack) tile = Grass;
                tilemap[static_cast<size_t>(row) * SIZE + col] = tile;
            }
        writeBytes(out_ / "tilemap", tilemap.data(), tilemap.size());

        std::string texturelist, tileinfo;
        for (const TileStyle& style : TILES) {
            Image texture(64, 64, 3);
            uint32_t seed = 12345 + style.r;
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x) {
                    seed = seed * 1103515245u + 12345u;
                    int noise = static_cast<int>((seed >> 16) % 25) - 12;
                    uint8_t* p = texture.at(x, y);
                    p[0] = static_cast<uint8_t>(std::clamp(style.r + noise, 0, 255));
                    p[1] = static_cast<uint8_t>(std::clamp(style.g + noise, 0, 255));
                    p[2] = static_cast<uint8_t>(std::clamp(style.b + noise, 0, 255));
                }
            writePpm(out_ / "tile" / style.file, texture);

            // Both lists take paths from the game folder. "@" is only written in tileinfo.
            const std::string path = name_ + "/tile/" + style.file;
            texturelist += path + "\n";
            tileinfo += format("friction %.2f %.1f\n", style.grip, 3.0, 0) + format("friction %.2f %.1f\n", style.grip * 1.15, 10.0, 0)
                      + "roll_resist 15 40 0\nroll_resist 60 85 30\ntexture @" + path + "\n" + roost(style) + "addtile\n\n";
        }
        writeText(out_ / "texturelist", texturelist);
        writeText(out_ / "tileinfo", tileinfo);

        writeShading();
    }

    // A grey relief picture, as TerrainEd-style tracks ship. Current versions of the game light the
    // ground themselves and only write this file, but it costs little to include.
    void writeShading()
    {
        const int size = heights_.width;
        const double unit = terrain_.heightScale * FEET_PER_METRE / 65535.0;
        Image shading(size, size, 3);
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x) {
                int xa = std::max(x - 1, 0), xb = std::min(x + 1, size - 1);
                int ya = std::max(y - 1, 0), yb = std::min(y + 1, size - 1);
                double gx = (heights_.at(xb, y) - heights_.at(xa, y)) * unit / ((xb - xa) * spacingFeet_);
                double gy = (heights_.at(x, yb) - heights_.at(x, ya)) * unit / ((yb - ya) * spacingFeet_);
                // Light from the north-west.
                double light = (gx * 0.5 + gy * 0.5 + 0.7) / std::sqrt((gx * gx + gy * gy + 1) * 0.99);
                uint8_t value = static_cast<uint8_t>(std::clamp(70 + 180 * light, 40.0, 255.0));
                uint8_t* p = shading.at(x, y);
                p[0] = p[1] = p[2] = value;
            }
        writePpm(out_ / "shading.ppm", shading);
    }

    // The painted ground of the .map, laid over the tiles as a grid of large decals.
    void writeDecals()
    {
        if (!scene_ || scene_->layers.empty()) {
            writeText(out_ / "decals", "");
            return;
        }
        constexpr int PIXELS = 1024;
        const int grid = quality_.ground / PIXELS;
        std::cout << "Painting the ground from " << scene_->layers.size() << " layers\n";
        const GroundPainter painter(*scene_, extent_, quality_.ground);
        fs::create_directories(out_ / "ground");
        const double width = extent_ * FEET_PER_METRE / grid;
        std::string decals;
        for (int row = 0; row < grid; ++row)
            for (int col = 0; col < grid; ++col) {
                const Image piece = painter.piece(col * PIXELS, row * PIXELS, PIXELS);
                const std::string file = "ground_" + std::to_string(row) + "_" + std::to_string(col) + ".png";
                writePng(out_ / "ground" / file, piece);
                // "[x z] angle size stretch picture": at angle 0 the picture's top faces north.
                decals += format("[%.6f %.6f] 0.000000 %.6f", (col + 0.5) * width, (row + 0.5) * width, width) + " 1.000000 @"
                          + name_ + "/ground/" + file + "\n";
            }
        writeText(out_ / "decals", decals);
    }

    void writeScenery()
    {
        if (!scene_) {
            writeText(out_ / "statues", "");
            return;
        }
        const int middle = heights_.width / 2;
        const double height = heights_.at(middle, middle) * terrain_.heightScale * FEET_PER_METRE / 65535.0;
        std::cout << "Writing scenery\n";
        SceneryWriter(*scene_, out_, name_, extent_, height, quality_.texture).run();
    }

    Gate gateAt(const Centerline& line, double distance, double widthMetres, double offsetMetres) const
    {
        Pose pose = line.at(distance);
        Vec2 centre = pose.position + rightOf(pose.heading) * offsetMetres;
        Gate g;
        g.width = widthMetres * FEET_PER_METRE;
        g.x = toFeetX(centre.x);
        g.z = toFeetZ(centre.z);
        g.dx = std::sin(pose.heading) * g.width;
        g.dz = -std::cos(pose.heading) * g.width;
        return g;
    }

    void writeGates()
    {
        if (terrain_.centerlines.empty()) {
            std::cout << "No centerline found: timing gates not written\n";
            return;
        }
        const Centerline& main = terrain_.centerlines[0];
        const double total = main.length();

        double finish = 0, width = 14, offset = 0;
        if (const Block* f = race_.block("finish_line")) {
            finish = std::clamp(f->number("long"), 0.0, total);
            double left = f->number("left", -7), right = f->number("right", 7);
            width = std::max(right - left, 4.0);
            offset = (left + right) / 2;
        }

        std::vector<Gate> gates;
        std::vector<int> firstLap, normalLap;

        // The start straight is only used to find where the pack joins the lap. Riders head from the
        // gate straight to the first checkpoint after that point, so no narrow gate can be missed.
        double joinAt = -1;
        if (terrain_.centerlines.size() > 1) {
            const Centerline& start = terrain_.centerlines[1];
            joinAt = main.nearest(start.at(start.length()).position);
        }

        // The lap runs from just after the finish line round to the finish line, which is last.
        const bool loop = main.closed();
        const double span = loop ? total : total - finish;
        const double lapStart = loop ? finish : 0;
        const int count = std::max(4, static_cast<int>(std::ceil(span / 30)));
        const double joinProgress = joinAt < 0 ? 0 : std::fmod(joinAt - lapStart + total, total);
        for (int i = 1; i <= count; ++i) {
            double progress = span * i / count;
            double distance = loop ? std::fmod(finish + progress, total) : progress;
            normalLap.push_back(static_cast<int>(gates.size()));
            if (progress >= joinProgress || i == count) firstLap.push_back(static_cast<int>(gates.size()));
            gates.push_back(gateAt(main, distance, width, offset));
        }

        std::string text = "startinggate:\n";
        int stalls = 0;
        // "starting_grid" is the start gate ("pit_lane" holds the pit stalls). Positions are given
        // as a distance along the race line and a sideways offset from it.
        if (const Block* grid = race_.block("starting_grid")) {
            const int count = std::min(static_cast<int>(grid->number("numstalls", 40)), 64);
            for (int i = 0; i < count; ++i) {
                const Block* stall = grid->block("stall" + std::to_string(i));
                if (!stall) break;
                Pose pose = main.at(stall->number("long"));
                Vec2 p = pose.position + rightOf(pose.heading) * stall->number("lat");
                double heading = pose.heading + rad(stall->number("angle"));
                // MX Simulator faces (-sin a, -cos a), which is compass heading -a.
                text += format("[%.6f 0.000000 %.6f] %.6f\n", toFeetX(p.x), toFeetZ(p.z), std::remainder(-heading, 2 * PI));
                ++stalls;
            }
        }
        if (!stalls) std::cout << "Warning: no starting grid found in the .rdf\n";
        text += "checkpoints:\n";
        for (const Gate& g : gates)
            text += format("%.6f [%.6f 0.000000 %.6f] ", g.width, g.x, g.z) + format("[%.6f 0.000000 %.6f]\n", g.dx, g.dz, 0);
        auto list = [&text](const char* heading, const std::vector<int>& indices) {
            text += heading;
            for (int i : indices) text += std::to_string(i) + " ";
            text += "\n";
        };
        list("firstlap:\n", firstLap);
        list("normallap:\n", normalLap);
        writeText(out_ / "timing_gates", text);
        std::cout << "Race: " << static_cast<int>(total) << " m lap, " << gates.size() << " checkpoints, " << stalls << " gate stalls\n";
    }

    void writeExtras()
    {
        std::string title = name_;
        if (!ini_.empty()) {
            Block ini = parseConfig(readText(ini_));
            if (const Block* info = ini.block("info")) title = info->text("name", title);
        }
        writeText(out_ / "desc", title);

        Vec2 sunGround{-0.68, 0.55}; // x east, z south
        double sunUp = 0.4, sun[3] = {1, 1, 1}, ambient[3] = {0.35, 0.35, 0.35};
        std::string sky;
        if (!amb_.empty()) {
            Block amb = parseConfig(readText(amb_));
            sky = writeSkyBox(amb_.parent_path(), amb, out_, name_, quality_.texture);
            if (const Block* p = amb.block("sun_position")) {
                double x = p->number("x"), y = p->number("y", 1), z = p->number("z");
                double n = std::sqrt(x * x + y * y + z * z);
                if (n > 0) sunGround = {x / n, -z / n}, sunUp = y / n;
            }
            if (const Block* clear = amb.block("clear")) {
                auto colour = [clear](const char* key, double out[3]) {
                    if (const Block* c = clear->block(key)) out[0] = c->number("red", out[0]), out[1] = c->number("green", out[1]), out[2] = c->number("blue", out[2]);
                };
                colour("sun_color", sun);
                colour("ambient", ambient);
            }
        }
        writeText(out_ / "lighting", format("sun_vector [ %.4f %.4f %.4f ]\n", sunGround.x, sunUp, sunGround.z)
                                         + format("sun_color [ %.2f %.2f %.2f ]\n", sun[0], sun[1], sun[2])
                                         + format("ambient [ %.2f %.2f %.2f ]\n", ambient[0], ambient[1], ambient[2]) + sky);
        writeText(out_ / "billboards", "");
    }

    fs::path trh_, rdf_, ini_, amb_, map_, out_;
    std::unique_ptr<MapFile> scene_;
    const Quality& quality_;
    std::string name_;
    Terrain terrain_;
    Block race_;
    Height16 heights_;
    double extent_ = 0, spacingFeet_ = 0;
};

} // namespace

std::string checkMxSimulator(const fs::path& folder)
{
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(folder, error)) {
        const std::wstring file = entry.path().filename().wstring();
        if (file.size() > 4 && (file[0] | 32) == L'm' && (file[1] | 32) == L'x' && lower(entry.path().extension().string()) == ".exe")
            return "";
    }
    return "That folder does not contain MX Simulator.";
}

int main(int argc, char** argv)
{
    std::vector<std::string> args(argv + 1, argv + argc);
    std::string name;
    const Quality* quality = nullptr;
    for (size_t i = 0; i + 1 < args.size();) {
        if (args[i] == "--name") {
            name = args[i + 1];
        } else if (args[i] == "--quality") {
            quality = findQuality(args[i + 1]);
            if (!quality) {
                std::cerr << "error: quality must be original, high, medium or low\n";
                return 2;
            }
        } else {
            ++i;
            continue;
        }
        args.erase(args.begin() + i, args.begin() + i + 2);
    }
    if (args.size() > 2) {
        std::cerr << "usage: mxb2mxs [MX Bikes track folder] [output folder] [--name TrackName] [--quality original|high|medium|low]\n";
        return 2;
    }
    int status = 0;
    try {
        fs::path output = args.size() == 2 ? fs::path(args[1]) : fs::path();
        if (output.empty())
            output = rememberedFolder("mxsim_dir.txt", "Where is MX Simulator installed? (the folder with its .exe)",
                                      "C:\\Games\\MX Simulator", checkMxSimulator);
        std::string track = args.empty() ? std::string() : args[0];
        if (track.empty()) {
            std::cout << "MX Bikes track folder to convert (you can drag it onto this window):\n> " << std::flush;
            std::string answer;
            if (!readLine(answer) || answer.empty()) fail("no track folder given");
            track = fs::u8path(answer).string();
        }
        if (!quality) quality = &askQuality();
        Converter(track, output, name, *quality).run();
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << "\n";
        status = 1;
    }
    pauseBeforeClosing();
    return status;
}
