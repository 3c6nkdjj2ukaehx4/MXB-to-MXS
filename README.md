# MXB-to-MXS

Converts an MX Bikes track into an MX Simulator track. The reverse direction is
[MXS-to-MXB](../../../MXS-to-MXB).

## Protected tracks

Only plain, unpacked track folders are read. Locked or packaged tracks are not supported and will not
be: creators protect their tracks for a reason. Only convert tracks you have permission to use, and
do not redistribute someone else's work without their consent.

## Build

Windows with Visual Studio 2022 and CMake:

```
cmake -S . -B build
cmake --build build --config Release
```

## Use

```
build\Release\mxb2mxs.exe "path\to\MX Bikes track folder" "path\to\output" [--name TrackName]
```

The input folder needs the `.trh`; the `.rdf`, `.ini` and `.amb` are used if present. Copy the
resulting folder into your MX Simulator install folder without renaming it.

## What is converted

| Converted | Not converted |
|---|---|
| Terrain heights and size | 3D scenery (`.edf`, contents of `.map`) |
| Ground types (dirt, grass, sand, gravel) with generated textures | Original textures |
| Start gate, checkpoints, laps and finish | Cameras, sounds, marshals, pit lane |
| Sun and ambient light, track name | Skybox, billboards, statues, decals |

Heights are copied exactly when the source grid is square with 2^n+1 samples, otherwise resampled.

## Status

Tested offline on Somerset Valley MX. **Not yet tested inside MX Simulator.**

File format notes: [docs/FORMATS.md](docs/FORMATS.md). PNG support:
[lodepng](https://github.com/lvandeve/lodepng) (zlib license).
