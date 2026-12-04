# Third-party notices

The reconstruction as a whole is distributed under `COPYING` (GPL-3.0-or-later with id Software's additional terms).
The components below are included under their own terms.

## id Software (Quake III Arena, Return to Castle Wolfenstein, Wolfenstein: Enemy Territory)

Much of the tool library, the BSP, portal and visibility code and the shared engine code descends from code published by id Software
(for example `src/common/bspfile`, `polylib`, `mathlib`, `scriplib`, `threads`, `mutex`, `src/cod2map/bsp.c`, `tree.c`, `vis.c`,
`visflow.c`, `prtfile.c`, `qbsp.h`, `src/src/universal/com_files`, `com_math`, `com_memory`, `q_parse`, `q_shared` and
`src/libs/cmdlib`). Files that carry id Software's original header ("Copyright (C) 1999-2005 Id Software, Inc.", GNU GPL version 2 or,
at your option, any later version) keep it, and all of these files are used here under version 3. The id headers must not be removed.
The engine family includes the Return to Castle Wolfenstein / Enemy Territory versions; for that reason the additional terms that id
Software applied to those releases are part of `COPYING`. These reconstructed and adapted files are not an original id Software or
Infinity Ward source release.

## zlib 1.1.4 (`src/libs/zlib`)

Copyright (C) 1995-2002 Jean-loup Gailly and Mark Adler. The zlib licence (verbatim from `zlib.h`):

> This software is provided 'as-is', without any express or implied warranty. In no event will the authors be held
> liable for any damages arising from the use of this software.
>
> Permission is granted to anyone to use this software for any purpose, including commercial applications, and to alter
> it and redistribute it freely, subject to the following restrictions:
>
> 1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software.
>    If you use this software in a product, an acknowledgment in the product documentation would be appreciated but is not
>    required.
> 2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original software.
> 3. This notice may not be removed or altered from any source distribution.

This copy is altered from zlib 1.1.4, as the original program's build was:

- `infblock.c` defines the full `inflate_codes_state` structure (as `infcodes.c` does) instead of the one-member placeholder;
- `infutil.c` (`inflate_flush`) copies output only when the output pointer is non-null;
- `zutil.c` routes allocation through the engine allocator (marked "CoD adaptation" in the file).

All other zlib files are unchanged 1.1.4 sources. Original per-file copyright and licence notices are retained.

## minizip / unzip 0.15 (`src/libs/zlib/unzip.c`, `unzip_layout.h`)

"unzip 0.15 Copyright 1998 Gilles Vollant". The code was published by id Software inside the Quake III Arena GPL release, together
with the notice string kept in the source. In this program several archive routines (closing, global and per-file information,
directory iteration) were rewritten in the engine's style; those functions differ from the published text, the rest keeps it. This
version retains both the original minizip notice (which gives the zlib conditions of use and distribution) and the Quake-family GPL
header. No licence from a newer minizip release is substituted for these notices.

## Not included

No Microsoft software (compiler, linker, libraries, Platform SDK and DirectX SDK headers and import libraries) and no part of the
original `cod2map.exe` is distributed here. `build/sources/cod2map.json` stores recorded constants of the original executable (its
SHA-256, link timestamp, PDB GUID and age); they are data, not code. The Microsoft toolchain and SDK files must be supplied separately
under their own licences.
