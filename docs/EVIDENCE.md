# Evidence

The reconstruction is checked against one binary, the original `cod2map.exe` (Call of Duty 2 mod tools, linked 2006-03-08,
602,112 bytes). Everything else below informed names, types, file organization and code shape; it never replaced the byte comparison.

## The target itself

- Machine code, relocations, data, imports and the Rich header of `cod2map.exe`: the compiler (Visual C++ 7.1 13.10.3077, Rich
  product entries), the linker version, the import-library ages and the count of objects per compiler mode.
- Strings in the binary: assertion texts with expressions, source paths (`.\tris.cpp`, `\trees\cod2src\...`, `c:\trees\cod2src\...`)
  and line numbers, command-line options with their help texts, error and progress messages. Assertion strings fix expression spelling
  and file names; their line numbers are reproduced.
- The debug directory: PDB path `c:\trees\cod2\bin\cod2map.pdb`, which also fixes the original build folder.

## Published source

- id Software: Quake III Arena (`q3map`, `common`, `qcommon`) and the Return to Castle Wolfenstein and Wolfenstein: Enemy Territory
  source releases. The tool library (`cmdlib`, `bspfile`, `polylib`, `mathlib`, `scriplib`, `threads`, `mutex`), the shared engine
  code (`q_shared`, `q_parse`, `com_files`, `com_memory`) and the BSP, portal and visibility code descend from them; where the binary
  agrees, their text is kept as published.
- GtkRadiant and q3map2, which show later states of the same tool family.
- zlib 1.1.4 and minizip (unzip 0.15).

## Other builds of the same code family

- Call of Duty 2 for Xbox 360: linker maps of several 2005 builds (single player and multiplayer). They name engine functions and
  objects shared with the tool (`universal`, `qcommon`, `win32`, `xanim`) and the shared BSP and collision code.
- Call of Duty 2 for Mac (1.3): debug symbols with function names and structure layouts of the shared engine code.
- Call of Duty: World at War mod tools: the 2008 `cod2rad` build with its link map, which carries later versions of shared map-compiler
  files (for example the AABB tree code).
- Call of Duty 4 for Xbox 360 (2007): debug information with types, enums and local names of later versions of shared code.
- The Call of Duty 2 light compiler `cod2rad.exe` (2006), whose reconstruction shares the `common/`, `libs/` and engine files used here.
- The earlier Call of Duty and United Offensive map compilers (`q3map`) and their byte-identical reconstructions, the direct
  predecessors of this program (BSP, portals, visibility, triangle surfaces, lightmaps).

Later builds can differ from the 2006 program. Their evidence was used only where the compiled image agrees with it. Reconstructions
and decompilations by others were not used as evidence.
