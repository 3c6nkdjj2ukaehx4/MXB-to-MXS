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

Run `build\Release\mxb2mxs.exe`. The first time, it asks where MX Simulator is installed and saves the
answer in `mxsim_dir.txt` beside the executable (delete that file to be asked again). It then asks for
the track folder (or drag one onto the program) and converts it straight into the game folder.

```
mxb2mxs.exe ["MX Bikes track folder"] ["output folder"] [--name TrackName] [--quality original|high|medium|low]
```

The input folder needs the `.trh`; the `.map`, `.rdf`, `.ini` and `.amb` are used if present. An output
folder on the command line is used instead of the game folder. Do not rename the converted track.

It asks for a quality unless `--quality` is given; pressing Enter picks original.

| Quality | Scenery textures | Painted ground |
|---|---|---|
| original (default) | as in the track | 8192 pixels across |
| high | up to 2048 | 4096 |
| medium | up to 1024 | 4096 |
| low | up to 512 | 2048 |

Meshes and terrain heights are the same at every quality. Even original ground is coarser than in MX
Bikes, which tiles its dirt textures live instead of painting one picture.

## What is converted

| Converted | Not converted |
|---|---|
| Terrain heights and size | Skybox and other `.edf` files |
| Ground types (dirt, grass, sand, gravel) for grip and roost | Cameras, sounds, marshals, pit lane |
| Ground colour, painted from the layers in the `.map` onto 16 ground decals | Normal, specular and reflection maps |
| Scenery and its textures from the `.map`, as statues | Collision with scenery (you ride through it) |
| Start gate, checkpoints, laps and finish | Animated textures (first picture only) |
| Sun and ambient light, track name | |

The output is large for a detailed track (Somerset Valley: about 260 MB and 2.2 million
triangles), so it takes longer to load than a native track.

Heights are copied exactly when the source grid is square with 2^n+1 samples, otherwise resampled.

## Status

Tested on Somerset Valley MX. Terrain and scale load correctly in MX Simulator; scenery and its textures show
correctly. The ground painting has been checked offline but **not yet inside the game.**
Written for MX Simulator builds from 2026 (`mx-2026-05-14-1684.exe` tested).

File format notes: [docs/FORMATS.md](docs/FORMATS.md). PNG support:
[lodepng](https://github.com/lvandeve/lodepng) (zlib license).
