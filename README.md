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

The input folder needs the `.trh`; the `.map`, `.rdf`, `.ini` and `.amb` are used if present. Copy the
resulting folder into your MX Simulator install folder without renaming it.

## What is converted

| Converted | Not converted |
|---|---|
| Terrain heights and size | Skybox and other `.edf` files |
| Ground types (dirt, grass, sand, gravel) for grip and roost | Cameras, sounds, marshals, pit lane |
| Ground colour, baked from the painted layers in the `.map` | Normal, specular and reflection maps |
| Scenery and its textures from the `.map`, as statues | Collision with scenery (you ride through it) |
| Start gate, checkpoints, laps and finish | Animated textures (first picture only) |
| Sun and ambient light, track name | |

The output is large for a detailed track (Somerset Valley: about 260 MB and 2.2 million
triangles), so it takes longer to load than a native track.

Heights are copied exactly when the source grid is square with 2^n+1 samples, otherwise resampled.

## Status

Tested on Somerset Valley MX. Terrain and scale load correctly in MX Simulator; the ground colour and
scenery have been checked offline but **not yet inside the game.**

File format notes: [docs/FORMATS.md](docs/FORMATS.md). PNG support:
[lodepng](https://github.com/lvandeve/lodepng) (zlib license).
