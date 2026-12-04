# Building cod2map

```bat
python -I build\build.py --vc7 <Vc7-folder> --sdk <PlatformSDK-folder> --dxsdk <DirectX-SDK-folder> --link-sdk <import-library-folder> --strict-sources --identical
```

Run it with Python 3.9 or later from any working directory. The builder uses only Python's standard library and
`build/sources/cod2map.json`. It compiles all 65 translation units in the recorded order, links them and, with `--identical`,
writes the stamped copy described below. It never executes the resulting image.

## Toolchain (all SHA-256 pinned in the manifest)

| Option | Folder | Files checked |
| --- | --- | --- |
| `--vc7` | the `Vc7` folder of Visual C++ .NET 2003 (13.10.3077) | `bin/cl.exe`, `c1.dll`, `c1xx.dll`, `c2.dll`, `link.exe`, `lib.exe`, `msobj71.dll`, `mspdb71.dll`, `msvcr71.dll`, `msvcp71.dll`, `lib/libcmt.lib`, `libcpmt.lib`, `oldnames.lib`, `PlatformSDK/lib/kernel32.lib` |
| `--sdk` | Platform SDK headers (Windows Server 2003 SP1 Platform SDK) | `Include/windows.h`, `winnt.h`, `winbase.h`, `windef.h`, `rpcndr.h`, `basetsd.h` |
| `--dxsdk` | DirectX 9 SDK (Summer 2004) | `Include/d3dx9.h`, `d3d9.h`, `d3dx9mesh.h` |
| `--link-sdk` | a folder with `lib/user32.lib`, `lib/gdi32.lib`, `lib/d3dx9.lib` | the three import libraries |

The original import table was produced by import libraries of different ages, visible in its Rich header: `user32.lib` from the
July 2002 Platform SDK (import library tool 7.10.2067), `gdi32.lib` built by tool 7.10.2179 (the same age as Visual C++ 7.1's own
libraries), and `d3dx9.lib` of the DirectX SDK (August 2005), which links `D3DXOptimizeFaces` and `D3DXOptimizeVertices` from
`d3dx9_27.dll`. Other import libraries link, but give a different Rich header and import layout. The hashes the build expects are in
`library_files` of the manifest. Supply all Microsoft components yourself under their licenses; none is part of this repository.

## Source path

The original was compiled from `c:\trees\cod2src`: project files as `.\brush.c`, shared files with drive-less paths such as
`\trees\cod2src\common\bspfile.c`, and seven units (`tris.cpp`, `tris_mergeconcave.cpp`, `tris_mergeverts.cpp`, `tris_tesselate.cpp`,
`tris_tjunc.cpp`, `src/universal/com_math.cpp` and `src/qcommon/mem_track.cpp`) from drive `C:` itself. These strings end up in
assertion messages and the debug directory, so every compile runs from that path. The builder copies `src/` into a fresh stage under
`build/out/` and then

- maps a free drive letter (`W:` down to `M:`) to the stage with `SUBST` for the drive-less paths, and
- creates a junction `C:\trees` pointing at the stage for the units compiled from drive `C:`.

An existing `C:\trees` is refused, never changed. Cleanup removes only the mapping or junction the build created and never deletes the
target's contents.

## Outputs

`--out` selects a folder under `build/` (default `build/out/cod2map`). It receives `cod2map.exe` (the ordinary link), `cod2map.map`,
`cod2map.pdb`, the per-unit compile logs and `build_receipt.json` with every command and input hash. Compiler jobs run one at a time
with hidden windows at below-normal priority.

`--strict-sources` refuses to build unless every source and header hash equals the manifest. Without it, edited sources build too.

## Exact image

`--identical` writes a separate `cod2map_identical.exe`. It restores only the COFF and debug-directory timestamps and the RSDS PDB GUID
and age recorded in the manifest (`metadata`). It does not patch code, data, the Rich header or the PDB path, and refuses to run if
any other byte would change. Success requires the literal whole-file SHA-256:

```text
7a89d84dffd383a7e9c228fde1a812ab5b42341c923b03178e220574c70547ca
```

`build/stamp_meta.py extract --input <exe>` prints the same metadata fields of any image; `apply` writes a stamped copy.

## Wine

On other hosts, `--wine [command]` (default `wine`) runs the tools under Wine and `--wine-prefix` selects an existing prefix; the
build maps a free `dosdevices` drive to the stage and uses the prefix's `drive_c/trees`. This path has not been qualified; the release
hash was produced on Windows.
