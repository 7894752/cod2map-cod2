# Inferred names

The binary carries no symbol table, so every name in this source is recovered or inferred. A name is taken from the strongest
available witness, in this order:

1. **Published source.** Functions, types and variables that descend from Quake III Arena, Return to Castle Wolfenstein / Enemy
   Territory, zlib or minizip keep the published spelling (the tool library, BSP, portal and visibility code, shared engine helpers).
2. **Strings in `cod2map.exe`.** Assertion texts name variables, members and expressions; the command-line option table gives option
   names and their help texts; error and progress messages name many routines (`"ParseEntity: ..."`).
3. **Symbols of related original builds.** The Call of Duty 2 Xbox 360 linker maps (2005) name most of the shared engine and
   collision code; Call of Duty 2 Mac (1.3) and Call of Duty 4 Xbox 360 debug information give further engine names and types; the
   World at War `cod2rad` link map (2008) names later versions of shared map-compiler files such as the AABB tree code.
4. **The predecessors.** The Call of Duty and United Offensive `q3map` reconstructions, whose names come from the same kinds of
   witnesses, name the code that cod2map inherited (for example the triangle-surface driver family in `tris.cpp`).
5. **Descriptive names.** Large parts of the code that is new in Call of Duty 2 have no surviving symbol witness: the shadow geometry
   (`shadows.cpp`, `shadows_midpoint.cpp`), most of the triangle-surface pipeline (`tris_tesselate.cpp`, `tris_tjunc.cpp`,
   `tris_coalesce.cpp`, `tris_mergeconcave.cpp`, `tris_mergeverts.cpp`, `tris_gridtree.cpp`) and the command-line option handlers in
   `bsp.c`. Their functions are named after what the code does, in the style of the surrounding Quake / Call of Duty code, and keep any
   spelling an assertion string or message fixes. File names come from the assertion paths in the binary.

A spelling found in a sibling build (for example the World at War version of shared code) is evidence for the name, not proof that the
2006 CoD2 binary used it. Names from the published sources follow those sources exactly. Compiler-generated and runtime-library
symbols keep their generated names.
