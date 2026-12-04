# Source layout

The tree mirrors the original build folder `c:\trees\cod2src` (from the assertion strings and the PDB path): the map compiler's own
project folder next to shared folders of the tool library and the engine.

| Folder | Translation units | Contents |
| --- | ---: | --- |
| `src/cod2map/` | 29 | the map compiler: command line, map parsing, brushes, BSP tree, portals and visibility, leak files, patches and meshes, triangle surfaces (tesselation, T-junctions, coalescing, merging, grid tree), collision, shadow geometry, lightmaps, materials, threads, BSP writing |
| `src/common/` | 6 | Quake-family tool library: BSP file I/O, polygons, collision vectors, texture vectors, target platform, mutexes |
| `src/libs/cmdlib/` | 2 | command-line and file helpers, tool file system |
| `src/libs/zlib/` | 13 | zlib 1.1.4 and minizip, as altered in the original build (see THIRD_PARTY_NOTICES.md) |
| `src/src/universal/` | 10 | shared engine code: assertions, files, math, memory, shared helpers, dvars, parsing, surface flags, tangent space |
| `src/src/qcommon/` | 2 | memory tracking and threads |
| `src/src/win32/` | 1 | Windows helpers |
| `src/` | 2 | two engine-side units (`r_import_db.cpp`, `r_mem_track.cpp`) compiled from the project root |

`build/sources/cod2map.json` lists every translation unit with its compiler flags, language, the path it is compiled as and its
SHA-256, plus the 51 headers, in link order. Three units contain no code that reaches the image (`r_import_db.cpp`,
`r_mem_track.cpp`, `src/qcommon/mem_track.cpp`); the original link contained the same code-free objects, so they are kept in the
recorded order.

Project files are compiled as `.\brush.c`, shared files with drive-less paths (`\trees\cod2src\common\bspfile.c`), and seven units
from `c:\trees\cod2src` with the drive letter, exactly as the original did; this is why the build stages the tree under `\trees\cod2src`
on a mapped drive and on `C:`.
