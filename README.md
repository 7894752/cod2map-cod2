# cod2map — Call of Duty 2 Map Compiler (Byte-Identical Source)

Compiles with Visual C++ .NET 2003 (7.1) to the exact bytes of the original `cod2map.exe`, with the metadata stamp described below.

A source reconstruction of `cod2map.exe`, the map compiler (BSP tree, portals and visibility, triangle surfaces, collision, shadow
geometry and lightmap layout) that shipped with the Call of Duty 2 mod tools (linked 2006-03-08). The source is written so that
Microsoft Visual C++ 7.1 reproduces the original machine code and layout.

This project is not affiliated with or endorsed by Activision, Infinity Ward, id Software, ZeniMax or Microsoft.
"Call of Duty", "Quake" and "Wolfenstein" are trademarks of their respective owners and are used here only to describe what the code is.
No game data, no original binary and no Microsoft software is part of this repository.

## Status

- **1,635 of 1,635** project functions compile to the same bytes and relocations as the original, checked one by one.
- The program links normally. `--identical` writes a separate copy with the recorded link timestamp, PDB GUID and PDB age (28).
  That copy is **byte-identical** to the original: 602,112 bytes, SHA-256
  `7a89d84dffd383a7e9c228fde1a812ab5b42341c923b03178e220574c70547ca`. Code, data, imports, layout and the Rich header come from
  compilation and linking; the stamp changes only the metadata fields. The ordinary linked image is retained.
- Byte identity proves the compiled image, not the source text: where several spellings compile to the same bytes, the choice among them
  is not evidence about the original. See [docs/RECONSTRUCTION_NOTES.md](docs/RECONSTRUCTION_NOTES.md).

Details: [docs/KNOWN_DIFFERENCES.md](docs/KNOWN_DIFFERENCES.md). The C/C++ runtime and zlib are accounted for separately from the
project count.

## Requirements

- Windows and Python 3 (verified with Python 3.11; standard library only).
- Visual C++ .NET 2003: `cl.exe` 13.10.3077, `link.exe` 7.10.3077, with the static runtime libraries (`libcmt.lib`, `libcpmt.lib`,
  `oldnames.lib`) and its `PlatformSDK/lib/kernel32.lib`.
- Windows headers from the Windows Server 2003 SP1 Platform SDK and DirectX 9 headers from the DirectX SDK (Summer 2004).
- Three import libraries: `user32.lib` and `gdi32.lib` of the ages the original Rich header records, and `d3dx9.lib` from the
  DirectX SDK (August 2005), which imports `d3dx9_27.dll`. See [build/README.md](build/README.md). Every input is SHA-256 pinned;
  other compiler builds and SDK libraries do not give the same image.
- A free drive letter between `M:` and `W:`, and no existing `C:\trees`: the original was compiled under `c:\trees\cod2src`, and that
  path is part of the image (assertion strings, PDB path). The build maps it temporarily and removes only what it created.

## Build

With your installed, verified Visual C++ 7.1, SDK headers and import libraries:

```bat
python -I build\build.py --vc7 "C:\Program Files\Microsoft Visual Studio .NET 2003\Vc7" --sdk C:\path\to\PlatformSDK --dxsdk C:\path\to\dxsdk_sum2004 --link-sdk C:\path\to\link_sdk --strict-sources --identical
```

The build compiles 65 translation units (three of them code-free inputs that the original link also contained) from a 116-file source
set, links them in the recorded order and prints the result's SHA-256. It never runs the resulting program. The original executable
is not needed. See [build/README.md](build/README.md) for the exact components, hashes, options and outputs.

## Binaries

This repository contains no executables. The program it rebuilds is the original `cod2map.exe` from the Call of Duty 2 mod tools;
if you just need the tool, use the official mod tools.

## How the match is established

Each function is compiled with the original compiler and measured flags. Its instruction bytes, relocation targets, jump tables and
C++ exception-handling contributions must agree with the original. The complete linked image is then compared byte for byte,
including headers, data, imports and padding. The per-function checks used private tooling; the standalone build needs only the
source in `src/` and the manifest in `build/sources/cod2map.json`. Where several spellings give identical bytes, the choice among
them is not evidence about the original source.

## Repository layout

```
src/        the reconstruction (cod2map/, common/, libs/ cmdlib and zlib, src/ engine code: universal, qcommon, win32, xanim)
build/      build.py, stamp_meta.py, build.bat, sources/cod2map.json, README.md
docs/       known differences, evidence, source layout, inferred names, notes on what is proven and what is a choice
COPYING     GPLv3 with id Software's additional terms
THIRD_PARTY_NOTICES.md
```

## License

GPL-3.0-or-later with the additional terms id Software applied to its Wolfenstein source releases: see [COPYING](COPYING). Files that
carry id Software's original Quake III Arena header keep it (GPL version 2 or, at your option, any later version), which is used
here under version 3. Third-party code (zlib, minizip) is under its own terms: see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Credits

- Reconstruction by Jane.
- Published by Rose.

Evidence and sources (details in [EVIDENCE.md](docs/EVIDENCE.md) and [INFERRED_NAMES.md](docs/INFERRED_NAMES.md)):

- id Software: Quake III Arena (`q3map`, `common`, `qcommon`) and the Return to Castle Wolfenstein and Wolfenstein:
  Enemy Territory source releases, the base of the engine family.
- The GtkRadiant and q3map2 authors, whose published tools show the same family of code.
- Jean-loup Gailly and Mark Adler (zlib 1.1.4), Gilles Vollant (minizip).
- Function and variable names come from strings in the binary, the published sources above and the symbol tables, link maps and
  debug information of other builds of the same game family, wherever the compiled image agrees; the rest are descriptive.

## Ports

This repository is the byte-identical reference build and stays that way. Ports to x64, to modern compilers or to other
platforms are welcome as forks; the hope is that someone takes this on.
