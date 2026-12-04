# Reconstruction notes

What the byte comparison proves, what it leaves open, and which source forms were kept for a recorded reason.

## What is proven

Every project function (1,635) compiles with the original compiler and flags to the original instruction bytes, relocation
targets, jump tables and exception-handling data, and the complete linked image equals the original byte for byte apart from the
stamped metadata (see [KNOWN_DIFFERENCES.md](KNOWN_DIFFERENCES.md)). That fixes the program's behaviour, data layout, the order
of functions and data inside each object and the order of the objects themselves.

## What is a choice

Byte identity does not prove the source text. Many spellings compile to the same instructions: local variable names, the order of
some declarations, whether a helper is a macro or an inline function, comments and blank lines. Where evidence exists (published
Quake-family source, assertion strings in the binary, symbols of related builds) the source follows it; otherwise the most ordinary
form that reproduces the bytes was chosen. Assertion line numbers are part of the image; the source reproduces them with `#line`
directives where the reconstructed text does not have the original line count.

The source was reviewed against a fixed standard: no `volatile` or forced-inlining tricks, no inline assembly beyond the registered
sites below, no invented helper functions or casts that exist only to steer the compiler, one definition per name. Each place that
looks unusual but stays is listed below with its reason.

## Build facts that shape the code

- Visual C++ 7.1 13.10.3077, `/O2 /Ob2 /Oy- /GF /Gy /MT /GS /Zi` with automatic precompiled headers (`/YX`), C++ units with
  `/EHsc`; zlib and one library unit without `/Oy-`; no whole-program optimization.
- The original was compiled from `c:\trees\cod2src`: project files as `.\brush.c`, shared files with drive-less paths such as
  `\trees\cod2src\common\bspfile.c`. These strings are in assertion messages, so the build reproduces them exactly.
- Objects are linked in the original order with the import libraries of the ages the original Rich header records; the debug
  directory names `c:\trees\cod2\bin\cod2map.pdb`.

## Dead-code reconstructions

The original contains code that nothing in the program calls or reads (functions kept by the linker, data left in an object).
Where the surviving evidence does not recover such code, the source carries a minimal documented reconstruction that compiles to
the same bytes, marked in place with "Dead-code reconstruction (not original source)". Each one is listed here with its own note:

- `src/common/bspfile.c` line 364: legacy disk-light endian conversion. Existing dlight_t and numLights/dlights declarations retain this format. Original CoDMP R_LoadLights consumes 72-byte records with the corresponding 32-bit fields. The discarded helper identity and membership here are inferred.
- `src/src/universal/com_memory.cpp` line 368: helper name inferred. static void Hunk_EnumDataFor(fileData_s *fileData, int type, void (*func)(XAssetHeader data, void *inData), void *inData)
- `src/cod2map/lightmaps.c` line 36: CoD1 polygon helpers retained as unused static functions. Parsing these definitions affects when the header inline functions are emitted. Their original presence is inferred from diagnostics and object layout.
- `src/cod2map/lightmaps.c` line 252: Eight zero bytes separate the lightmap options from the block-list state. Their original declarations are unknown.
- `src/cod2map/materials.cpp` line 32: the retail materials .bss holds 44 unreferenced zero bytes between numShaderInfo and subdivisions (0x00A1BBB4..0x00A1BBDF); no retail instruction uses them
- `src/cod2map/materials.cpp` line 57: This returns zero; no caller or matching declaration was found in the surviving tool evidence.
- `src/cod2map/portals.c` line 1486: the retail portals .bss keeps three unreferenced zero bytes here (0x0151BC1E..0x0151BC20, between the assert flags of EmitOccluders and RemapPortalPlanes); no retail instruction uses them, names unknown
- `src/cod2map/shadows_midpoint.cpp` line 91: retail shadowMidGlob is 0x13C bytes (its first assert flag // follows at 0x0151BDD4); no retail instruction uses the last 4 bytes
- `src/cod2map/shadows_midpoint.cpp` line 1262: This returns true; no surviving caller or published merge-policy declaration identifies it. bool ShadowFragmentsAlwaysMergeable(void)
- `src/cod2map/shadows_midpoint.cpp` line 1268: This returns its third argument; no surviving caller identifies the arguments or merge policy. int ShadowFragmentMergeResult(int baseIndex, int otherIndex, int mergedIndex)
- `src/cod2map/shadows_midpoint.cpp` line 1274: This is an empty routine; no surviving caller or callback declaration identifies it. void ShadowFragmentMergeDone(void)
- `src/r_import_db.cpp` line 2: Original CoD2 Xbox maps record this module as one integer marker, with no functions or other data.
- `src/src/qcommon/mem_track.cpp` line 2: Original CoD2 Xbox maps record this module as one integer marker, with no functions or other data. The Mac compiland is empty.
- `src/cod2map/tris.cpp` line 1005: This calculates row rowSize + col; the surviving LU solver symbols do not name this helper. int LUMatrixIndex(int row, int col, int rowSize)
- `src/cod2map/tris.cpp` line 1011: This performs the same index calculation; no surviving declaration distinguishes its purpose. int LUVectorIndex(int row, int col, int rowSize)
- `src/cod2map/tris.cpp` line 1568: These allocation and release entry points each forward to one grid-tree operation. Their lifecycle brackets triangle winding processing. static void TrisAllocGridTree(void)
- `src/cod2map/tris_mergeconcave.cpp` line 1392: Read-only margin for expanding surface bounds. Original tools retain its three components, and a related tool passes the vector to these bounds operations. Component reads may become scalar constants. The declaration's file scope is inferred.
- `src/cod2map/tris_mergeverts.cpp` line 182: This is an empty routine; no surviving caller or winding-loop declaration identifies it. void FinishWindingLoops(void)

## Inline assembly

Inline assembly stays only where it is published Quake III code or where Visual C++ 7.1 provably cannot emit the original
instructions from C. Each of the 12 registered functions:

- `FastSinCos` in `src/src/universal/com_math.h`: Native paired x87 fsincos sequence (VC7.1 cannot emit fsincos from C);json). Renamed SinCos -> FastSinCos (CoD2 Xbox map has FastSinCosDouble
- `FastSinCosDouble` in `src/src/universal/com_math.h`: Native paired x87 fsincos sequence (double variant); Renamed SinCos_double -> FastSinCosDouble (CoD2 Xbox map name).
- `BoxOnPlaneSide` in `src/src/universal/com_math.cpp`: Hand-written x87 naked assembly from the published Quake III q_math.c (genuine lineage), present in the CoD1/UO q3map originals; kept as in the UO exception.
- `ftol` in `src/src/universal/com_math.h`: com_math.h inline ftol(float) (CoD2 Xbox name ?ftol@@YAJM@Z): hand x87 sequence `fld f; fadd bias(double 2^-30); fistp i` - VC7.1 converts float->int only through __ftol2 (no /QIfist), so the fistp rounding cannot come from C.
- `_copyDWord` in `src/src/universal/com_shared.cpp`: Hand-written x86 inline assembly from the published Quake III qcommon/common.c (genuine lineage, assumed original);c entry. CoD2 moved it to universal/com_shared.cpp (assert file name in Com_Memcpy).
- `Com_Memset` in `src/src/universal/com_shared.cpp`: Hand-written x86 inline assembly from the published Quake III qcommon/common.c (genuine lineage, assumed original);c entry. CoD2 moved it to universal/com_shared.cpp (assert file name in Com_Memcpy).
- `Com_Prefetch` in `src/src/universal/com_shared.cpp`: Hand-written x86 inline assembly from the published Quake III qcommon/common.c (genuine lineage, assumed original);c entry. CoD2 moved it to universal/com_shared.cpp (assert file name in Com_Memcpy).
- `Com_Memcpy` in `src/src/universal/com_shared.cpp`: Hand-written x86 inline assembly from the published Quake III qcommon/common.c (genuine lineage, assumed original);c entry. CoD2 moved it to universal/com_shared.cpp (assert file name in Com_Memcpy).
- `DoStackTrace` in `src/src/universal/assertive.cpp`: The frame chain is walked with inline asm (`mov frame, ebp`, then per frame `mov ecx, frame / mov eax, [ecx] / mov frame, eax / mov eax, [ecx + 4] / mov address, eax`): C cannot read EBP nor reproduce the memory-resident frame variable and the return address spilled into the argument slot.json, xmodelalias/aitype/... assertive.cpp DoStackTrace) - one shared universal/assertive.cpp revision.
- `FastFloor` in `src/common/q_round.h`: Biased x87 float->int conversion `fld value; fsub/fadd qword bias; fistp result` in the current rounding mode. VC7.1 converts float to int only through __ftol2 (truncating, no /QIfist) and floor/ceil are CRT calls, so the fistp sequence cannot come from C (same mechanism as the accepted com_math.h ftol entry and the CoD1/UO q3map q_round.h exceptions).
- `FastCeil` in `src/common/q_round.h`: Biased x87 float->int conversion `fld value; fsub/fadd qword bias; fistp result` in the current rounding mode. VC7.1 converts float to int only through __ftol2 (truncating, no /QIfist) and floor/ceil are CRT calls, so the fistp sequence cannot come from C (same mechanism as the accepted com_math.h ftol entry and the CoD1/UO q3map q_round.h exceptions).
- `FastRound` in `src/common/q_round.h`: Biased x87 float->int conversion `fld value; fsub/fadd qword bias; fistp result` in the current rounding mode. VC7.1 converts float to int only through __ftol2 (truncating, no /QIfist) and floor/ceil are CRT calls, so the fistp sequence cannot come from C (same mechanism as the accepted com_math.h ftol entry and the CoD1/UO q3map q_round.h exceptions).

## Reviewed constructs that stay

A standards check runs over the whole source and refuses machine-shaped constructs. These 52 places are kept, each with the
reason recorded in review:

- `src/common/cmdlib.h` (compiler pragma, `pragma intrinsic`): published Quake-family code: Q3 common/cmdlib.h:49 #pragma intrinsic(memset, memcpy)
- `src/src/universal/com_math.cpp` (compiler pragma, `pragma optimize`): published Quake-family code: Q3 common/mathlib.c:30 #pragma optimize("p", on)
- `src/cod2map/vis.h` (duplicate definition, `PORTALFILE`): published Quake-family code: Q3 q3map/vis.h:30 and q3map/prtfile.c:35 both #define PORTALFILE "PRT1"
- `src/cod2map/vis.h` (duplicate definition, `ON_EPSILON`): published Quake-family code: Q3 q3map/vis.h:32 and common/polylib.h:33 both #define ON_EPSILON
- `src/cod2map/vis.h` (duplicate definition, `MAX_POINTS_ON_WINDING`): published Quake-family code: Q3 q3map/vis.h:48 and common/polylib.h:29 both #define MAX_POINTS_ON_WINDING 64
- `src/cod2map/tris_mergeconcave.cpp` (duplicate definition, `MAX_POINTS_ON_CONCAVE_WINDING`): two original per-file definitions: the assert texts of AddTriSurfHole (0x43A0F0) and MergeTriSurfListIntoConcave (0x43BD50) carry the expanded spelling 16384 (tris_tjunc.cpp spells 0x4000); one shared tris.h definition changes those strings (measured 2026-11-26)
- `src/cod2map/shadows_midpoint.cpp` (compiler pragma, `pragma optimize`): user-approved 2026-11-28: #pragma optimize("y", on) around #include <math.h> - the target has the math.h float inlines ceilf/fabsf/ceil(float)/fabs(float) without frame pointers while every other function keeps /Oy- frames (same in com_math.cpp for floorf/logf/sinf/tanf)
- `src/common/cmdlib.h` (duplicate definition, `MEM_BLOCKSIZE`): Published Q3 has independent common and private cmdlib providers; both original macro sites are retained.
- `src/common/mathlib.h` (duplicate definition, `DEG2RAD`): Published Q3 tool math and IW universal math have separate formulas and constant precision.
- `src/common/mathlib.h` (duplicate definition, `RAD2DEG`): Published Q3 tool math and engine math retain their separate original macro providers.
- `src/src/universal/com_files.cpp` (duplicate definition, `MAX_FOUND_FILES`): Published Q3 defines the same per-file search limit in its filesystem and Win32 backend. Both use the published 0x1000 spelling.
- `src/cod2map/bsp.c` (overloaded name, `Com_DPrintf`): two original definitions in the retail image: bsp.c Com_DPrintf at 0x00406DB0 and libs/cmdlib/cmdlib.cpp Com_DPrintf at 0x0040D0E0 (separate cmdlib library object); both bodies are byte-proven
- `src/common/bspfile.c` (overloaded name, `GetBspExtension`): two original definitions in the retail image: C bspfile.c GetBspExtension at 0x0040C090 and C++ com_files.cpp ?GetBspExtension@@YAPBDXZ at 0x004475B0 (different linkage, both called); both bodies are byte-proven
- `src/cod2map/shadows.cpp` (overloaded name, `AddShadowCasterTri`): two distinct retail functions: shadows.cpp AddShadowCasterTri(usage, v0, v1, v2) at 0x00424630 (called by tris.cpp AddShadowCasterTris) and shadows_midpoint.cpp AddShadowCasterTri(usage, corners) at 0x00427BF0; C++ overloads in two TUs, both bodies byte-proven
- `src/cod2map/map.c` (reviewed form, `char	string[32];`): Published Quake III Arena donor uses the identical literal at q3map/map.c:585; no unrelated equal-valued constant substituted.
- `src/cod2map/qbsp.h` (reviewed form, `extern	char		outbase[32];`): Published Quake III Arena donor uses the identical literal at q3map/qbsp.h:219; no unrelated equal-valued constant substituted.
- `src/cod2map/surface.c` (reviewed form, `if ( w->numpoints > 64 ) {`): Published Quake III Arena donor uses the identical literal at q3map/surface.c:74; no unrelated equal-valued constant substituted.
- `src/cod2map/threads.c` (reviewed form, `if (numthreads < 1 || numthreads > 32)`): Published Quake III Arena donor uses the identical literal at common/threads.c:120; no unrelated equal-valued constant substituted.
- `src/cod2map/vis.c` (reviewed form, `extern	char		outbase[32];`): Published Quake III Arena donor uses the identical literal at q3map/vis.c:34; no unrelated equal-valued constant substituted.
- `src/cod2map/vis.c` (reviewed form, `char		inbase[32];`): Published Quake III Arena donor uses the identical literal at q3map/vis.c:40; no unrelated equal-valued constant substituted.
- `src/cod2map/visflow.c` (reviewed form, `vec_t	dists[128];`): Published Quake III Arena donor uses the identical literal at q3map/visflow.c:121; no unrelated equal-valued constant substituted.
- `src/cod2map/visflow.c` (reviewed form, `int		sides[128];`): Published Quake III Arena donor uses the identical literal at q3map/visflow.c:122; no unrelated equal-valued constant substituted.
- `src/cod2map/visflow.c` (reviewed form, `vec_t	dists[128];`): Published Quake III Arena donor uses the identical literal at q3map/visflow.c:1061; no unrelated equal-valued constant substituted.
- `src/cod2map/visflow.c` (reviewed form, `int		sides[128];`): Published Quake III Arena donor uses the identical literal at q3map/visflow.c:1062; no unrelated equal-valued constant substituted.
- `src/cod2map/tris_tjunc.cpp` (reviewed form, `w->numpoints > 0 && w->numpoints < 16384`): Retail assertion preserves decimal 16384; assertWithInt expands macro arguments before stringification. The existing per-file MAX_POINTS_ON_CONCAVE_WINDING expands to 0x4000 and would change the original assertion string. No evidence for a separate decimal name at this site.
- `src/common/bspfile.c` (reviewed form, `b3 = ( l >> 16 ) & 255;`): LongSwap donor byte-extraction shift; not a map/content constant.
- `src/common/bspfile.c` (reviewed form, `while (s >= e && *s <= 32)`): StripTrailing donor ASCII cutoff; not a map/content constant.
- `src/common/bspfile.c` (reviewed form, `char	line[2048];`): UnparseEntities donor formatting buffer; the IW WithOrigins variant repeats the same key/value and line buffers; not a map/content constant.
- `src/libs/cmdlib/cmdlib.cpp` (reviewed form, `char    temp[128];`): DefaultPath donor path scratch buffer; not a map/content constant.
- `src/libs/cmdlib/cmdlib.cpp` (reviewed form, `char text[4096];`): _printf donor formatting buffer; not a map/content constant.
- `src/src/universal/q_parse.cpp` (reviewed form, `char string[4096];`): COM_ParseError donor message formatting buffer; not a map/content constant.
- `src/src/universal/q_parse.cpp` (reviewed form, `char string[4096];`): COM_ParseWarning donor message formatting buffer; not a map/content constant.
- `src/src/universal/q_shared.cpp` (reviewed form, `b3 = ( l >> 16 ) & 255;`): LongSwap donor byte extraction; same byte extraction for b3 in 64-bit extension; not a map/content constant.
- `src/src/universal/q_shared.cpp` (reviewed form, `return c >= 0x20 && c <= 0x7E;`): Q_isprint donor ASCII lower bound; not a map/content constant.
- `src/cod2map/bsp.c` (reviewed form, `blockSize > 0 && blockSize <= 64`): Q3 q3map/facebsp.c defines BLOCK_SIZE 1024 for BSP splitting, common/l3dslib.c defines BLOCK_SIZE 4096 for 3DS IO; neither is this option minimum. No matching 64-unit clamp/name in Q3, CoD2 Mac STABS/assertions or CoD4 PDB enums; unrelated filesystem and compression BlockSize hits. Retail option diagnostic proves behavior, not source spelling.
- `src/cod2map/lightmaps.c` (reviewed form, `dvList[2][0x10000]`): Q3 common/qfiles.h MAX_MAP_DRAW_VERTS 0x80000 is a map-wide limit, q3map/tjunction.c MAX_SURFACE_VERTS 256 is a different scratch array. CoD2 retail asserts use ARRAY_COUNT(dvList[0/1]), not a constant name; no CompareSurfaceTouch/dvList/GetSurfaceVertsInBounds or same-domain limit in Mac STABS/strings or CoD4 PDBs.
- `src/cod2map/materials.cpp` (reviewed form, `info->toolFlags & 0x80`): CoD2 Mac STABS infoParm_t and MaterialInfoObj_s and CoD4 PDB LF_MEMBER toolFlags identify the integer field, but do not identify bit 0x80. Q3 shader source lacks centerTexCoords/toolFlags. XCONFIG_MEDIA_CENTER_SERVER_FLAG is unrelated; CONTENTS_MISSILECLIP/CONTENTS_NOTTEAM1/SURF_NODRAW are different fields. No authenticated same-domain enumerator.
- `src/cod2map/tris.cpp` (reviewed form, `used[64]`): CoalesceChainsMatch/CountCoalesceChain/used[64] has no Q3 donor or same-domain name in Mac STABS/constant strings or CoD4 PDBs; max_chain/max_coalesce_loops hits are compression structures. Canonical code bounds and clears the local array using ARRAY_COUNT/sizeof. MAX_QPATH/MAX_SEPERATORS are unrelated.
- `src/common/bspfile.c` (reviewed form, `char	origin[32], search[256], originCopy[256];`): Origin value formatting buffer; MAX_KEY governs entity keys, not origin value text, and MAX_PATCH_SIZE governs geometry. Preserve evidenced extent.
- `src/common/polylib.c` (reviewed form, `byte	culled[16384];`): Generic point-list culling scratch array, not the global BSP portal-vertex lump. Original assertion bounds arbitrary pointCount by ARRAY_COUNT(culled); no portal-lump relation established.
- `src/src/universal/assertive.cpp` (reviewed form, `static char message[4096] = { 0 };`): Assertion diagnostic text storage, not map occluder or cull-group count.
- `src/src/universal/assertive.cpp` (reviewed form, `char pattern[2048];`): Windows linker-map diagnostic pathname/name scratch storage, not BSP portal/cull-group/light count.
- `src/src/universal/assertive.cpp` (reviewed form, `char path[2048];`): Windows linker-map diagnostic pathname/name scratch storage, not BSP portal/cull-group/light count.
- `src/src/universal/assertive.cpp` (reviewed form, `char moduleName[2048];`): Windows linker-map diagnostic pathname/name scratch storage, not BSP portal/cull-group/light count.
- `src/src/universal/dvar.cpp` (reviewed form, `char string[32];`): Scalar Dvar conversion scratch text, unrelated to entity keys or patch size; direct scalar formatting donor uses literal 32.
- `src/src/universal/dvar.cpp` (reviewed form, `char string[64];`): Two-component formatted Dvar string capacity, not game path or separator count. Sibling component counts 32/64/96/128; no recovered original macro token.
- `src/src/universal/dvar.cpp` (reviewed form, `char string[128];`): Four-component Dvar value formatting storage, not portals on leaf. Sibling component counts 32/64/96/128; no recovered original macro token.
- `src/src/universal/dvar.cpp` (reviewed form, `bool wasRead[16384];`): Requested-Dvar-list bookkeeping, not portal vertices; DVAR_POOL_SIZE is 1280 in this tool, and original assert bounds numDvars by ARRAY_COUNT(wasRead).
- `src/src/universal/q_parse.cpp` (reviewed form, `char parseFile[64];`): Parser session diagnostic label, not necessarily a game pathname (e.g. original BSP entity parsing supplies LUMP_ENTITIES). Donor used a token-sized diagnostic label, not MAX_QPATH. Retain original CoD2 diagnostic-label extent rather than assign an unproved pathname/separator limit.
- `src/src/universal/q_shared.cpp` (reviewed form, `b5 = ( l >> 32 ) & 255;`): Long64Swap byte extraction; 32 is a bit position, unrelated to CONTENTS_WATER or SURF_NOMARKS.
- `src/src/universal/com_vector.h` (reviewed form, `return b | ( g << 8 ) | ( r << 16 ) | ( a * 0x1000000u );`): Packed BGRA byte positions, not CONTENTS_GLASS/CONTENTS_SLIME/SURF_NOIMPACT. Original Microsoft DirectX SDK d3d9types.h36-39 maps unsigned 8-bit channels to D3DCOLOR_ARGB using r<<16 and g<<8. This retained literal is the channel bit position; the lint bound regex sees the second < of << as a comparison. No unrelated named material/surface constant applies.
- `src/src/xanim/xanim_public.h` (compiler pragma, `pragma optimize`): Lead2026-12-04 09:47 explicitly accepts moving the existing required quaternion-helper precision scope from its include wrapper into its sole owning header; exact original directive placement remains unrecovered. Same two directives, no new option or scope contents.
