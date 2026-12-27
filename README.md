# MXB-to-MXS

Turns an **MX Bikes** track into an **MX Simulator** track and puts it in your game for you.

Going the other way? Use [MXS-to-MXB](https://github.com/3c6nkdjj2ukaehx4/MXS-to-MXB).

## What you need

- Windows
- MX Simulator, a 2026 version
- An MX Bikes track as a normal folder. Open it and you should see a `.trh` file inside.

Locked or packaged tracks do not work, and never will. Creators protect their work for a reason.

## How to use it

1. Double-click `mxb2mxs.exe`.
2. **First time only:** it asks where MX Simulator is installed. Type the folder, or press Enter if the
   one it suggests is right.
3. Drag your MX Bikes track folder onto the window and press Enter.
4. Pick a quality. If you are not sure, just press Enter.
5. Start MX Simulator. The track is in your track list.

That is it. You do not need to copy any files.

## Quality

| Pick | What you get |
|---|---|
| **1 – Original** (default) | Sharpest. Biggest files, slowest to load. |
| 2 – High | A bit smaller |
| 3 – Medium | Smaller again |
| 4 – Low | Smallest and fastest, but blurry |

If the game stutters, crashes or takes too long to load, convert the track again with a lower number.

## What you get

| Comes across | Does not come across |
|---|---|
| Jumps and ground shape | Clouds that move |
| Dirt and grass colours | Sounds, cameras, marshals, pit lane |
| Trees, buildings, fences, banners and other objects | Shine and bump effects |
| Start gate, checkpoints and finish | Moving textures |
| The sky | |

Good to know:

- You can ride **through** trees and other objects.
- The ground looks a little softer up close than in MX Bikes.

## Problems

**It saved the wrong game folder.** Delete `mxsim_dir.txt` (next to `mxb2mxs.exe`) and run it again.

**The ground or objects look wrong.** Check that you run a 2026 version of MX Simulator. Older versions
draw tracks differently.

**It asks where MX Bikes is installed.** Many tracks use one of the skies that come with MX Bikes. Type
the game's program folder (the one with `mxbikes.exe`), or press Enter to do without that sky. It is
normally found by itself through Steam.

## For developers

Build with Visual Studio 2022 and CMake. The program ends up at `build\Release\mxb2mxs.exe`.

```
cmake -S . -B build
cmake --build build --config Release
```

Command line, to skip the questions:

```
mxb2mxs.exe ["track folder"] ["output folder"] [--quality original|high|medium|low] [--name TrackName]
```

Giving an output folder writes the track there instead of into the game.

File format notes are in [docs/FORMATS.md](docs/FORMATS.md). PNG support is
[lodepng](https://github.com/lvandeve/lodepng) (zlib license).

Only convert tracks you have permission to use, and do not share someone else's work without asking.
