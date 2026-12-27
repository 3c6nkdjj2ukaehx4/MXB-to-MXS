# Track file formats

Notes used by the converters. MX Simulator details come from analysing how `mxsim.exe` loads plain
track folders. MX Bikes details come from PiBoSo's public
[track creation guide](https://docs.piboso.com/wiki/index.php/MXB_Track_Creation_Guide), their
example track and tools, and inspection of unprotected track files. No protection or locking scheme
(`.scram`, MX Bikes track locking) was examined.

## MX Simulator (plain track folder)

Units are feet. x = east (image column), z = south (image row), y = up.

| File | Content |
|---|---|
| `terrain.hf` | `n spacing min max`; grid is `(2<<n)+1` square, world width `(2<<n)*spacing` |
| `terrain.png` | 16-bit greyscale; height = `min + v/65535*(max-min)` |
| `tilemap` | one byte per cell, square; indexes the `tileinfo` blocks / `texturelist` lines |
| `tileinfo` | per ground type: friction, roll resistance, texture, roost, then `addtile` |
| `texturelist` | base texture followed by further textures |
| `shading.ppm` | multiplied with the ground texture |
| `timing_gates` | `startinggate:` position + angle (facing `(-sin a, -cos a)`), `checkpoints:` width, centre, direction x width; `firstlap:` / `normallap:` indices, last one is the finish |
| `lighting`, `desc` | sun vector/colours, track name |

## MX Bikes

Units are metres. x = east, z = north, y = up. Headings are clockwise from north.

### `.trh` (compiled physics terrain)

```
"TRH\0"  u32 nx  u32 nz
i16 height[nz][nx]          value - 32768, south row first
f32 size_x  f32 height_scale  f32 size_z   u32 0 0 0
u32 materials { u32 id, f32 thickness, u32 w, u32 h, u8 mask[w*h] }   (south row first)
u32 surfaces  { u32 type, u32 w, u32 h, u8 mask[w*h] }
... race data, centerline, start centerline
```

Materials: grass 4, sand 5, soil 7, soft soil 10, compact soil 11, gravel 12.
Surfaces: pit 1, off 4, start 5.

A centerline is `u32 count` followed by 60-byte records:
`u32 type (0 straight, 1 curve), f32 length, radius, angle, height, start distance, 3x3 matrix`.
The matrix rows are `(right.x, fwd.x, x)`, `(right.z, fwd.z, z)`, `(0, 0, 1)`. Positive radius turns right.

### `.rdf`

`starting_grid` is the start gate and `pit_lane` the pit stalls. Stalls are given as `long` (distance
along the centerline), `lat` (positive to the right) and `angle` (relative to the centerline heading).

### Building a track

```
terrained.exe track.hmf name/name.map params.ini
terrained.exe track.tht name/name.trh trh_params.ini     (trh_params.ini needs type=3)
tracked.exe -merge name/name.trh cl name.tcl sa name_start.tcl
```

## Scenery and ground colour

### MX Simulator statues and `.jm` models

`statues` has one object per line: `[x y z] yaw @Track/model.jm @Track/texture.png shape`.

- `y` is added to the terrain height at `(x, z)`.
- `yaw` of -2 pi or less keeps the object upright; otherwise it leans with the terrain. 3.25 or more
  makes it turn to face the camera.
- `texture` must not be `null`, or the object is not drawn. `shape` (collision spheres) may be `null`.

`.jm` is text: `JM1`, then groups of five numbers (all 0 = no shine), `vertices triangles`, one
`x y z nx ny nz u v` line per vertex and three indices per triangle. `v = 1` is the top of the picture.
Front faces are anticlockwise, back faces are not drawn, and pixels with alpha below 0.75 are
discarded. A texture only tiles if its name contains `-repeat.`.

### MX Simulator ground colour

Current builds draw the ground from the `tileinfo` pictures (paths from the game folder), then paint
`decals` on top: `[x z] angle size stretch @Track/picture.png` per line. The picture is centred on
`(x, z)`, `size` wide and `stretch x size` long; at angle 0 its top faces north. `shading.ppm` is
written by the track editor but not read. Older builds (the small `mxsim.exe`) did read it, so check
which program is running before relying on either.

### MX Bikes `.map`

Starts `MP2\0`, then a version (304 tested). In order:

1. Materials: count, 56-byte records (floats 1-3 colour, word 11 = texture index + 1).
2. Vertices: count, then whole arrays of position (12 bytes each), two UV sets and other data, with
   normals starting `52 x count` bytes in; 80 bytes per vertex in total.
3. Triangles: count, 3 x u32.
4. Octree: count, 44-byte nodes each followed by 24-byte batches
   (`flag, material, first triangle, triangles, first vertex, vertices`).
5. Textures: count, each a name, size and raw-deflate image (rows bottom-up) with optional extra maps.
6. Further sections, then a copy of the heightmap and the painted ground layers: each has a texture,
   a repeat count and a greyscale coverage mask.

See `src/map.hpp` for the exact field order.

### Sky

The `.amb` names a ring around the horizon (`background =`) and, per weather, a dome (`sky =`, turned by
`sky_rot` degrees). A name starting `*` is a shared sky in the game's `misc.pkz` (`misc/skies/`).

`.edf`: `EDF\0`, bounding box, materials as in `.map`, vertex count, vertex arrays (72 bytes per vertex:
positions first, then texture coordinates), triangle count and triangles, object count, then per object
`name[100]`, a parent number and a 4x4 row matrix, and the pictures (same record as in `.map`). The
matrix matters: the stock sky dome is turned about 65 degrees.

MX Simulator draws `sky_n`, `sky_e`, `sky_s`, `sky_w`, `sky_u` from `lighting` as five sides of a box.
