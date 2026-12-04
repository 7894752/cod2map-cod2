# Known differences and limits

The verified stamped image has **zero differing, added or missing bytes** compared with the original `cod2map.exe` from the
Call of Duty 2 mod tools: **602,112 bytes**, SHA-256 `7a89d84dffd383a7e9c228fde1a812ab5b42341c923b03178e220574c70547ca`.
All **1,635 project functions** pass complete-body byte and relocation checks; the C/C++ runtime and zlib are counted separately.
The manifest's 65 translation units link normally, in the recorded order, without forced or duplicate symbols.

## Metadata that changes with each link

The ordinary linked image receives a fresh link timestamp and CodeView identity. `--identical` keeps that ordinary image and writes a
separate `cod2map_identical.exe` with the recorded values:

| Field | Original value |
| --- | --- |
| COFF and debug timestamps | 1141778678 / `0x440E28F6` (2006-03-08) |
| RSDS GUID bytes | `68c7786d090e3443b9c1584fafa6c251` |
| PDB age | 28 |
| PE checksum | 0 in the original and in the ordinary link (not set by this linker configuration) |

The original PDB path, `c:\trees\cod2\bin\cod2map.pdb`, is given to the linker (`/PDBALTPATH`). The stamp changes only the
timestamps and the RSDS GUID/age. Headers, sections, instructions, constants, initialized data, imports, padding and the Rich table
otherwise come from ordinary compilation and linking.

## Repeat the comparison

```text
python -I build/build.py --vc7 <Vc7> --sdk <PlatformSDK> --dxsdk <DirectX-SDK> --link-sdk <import-libraries> --strict-sources --identical
python -I build/stamp_meta.py extract --input <original-exe>
```

Require the full hash above and the final line `IDENTICAL (literal SHA-256)`. The second command prints the original's metadata fields
for comparison with the manifest. Neither command executes the resulting program. See [build instructions](../build/README.md).

## Source-level limits

Image identity does not recover exact local names, helper spelling, file names or header organization. Equivalent source expressions
can generate the same bytes. Record layouts are constrained by their accesses without revealing every member's original type or purpose.
Code that the original program contains but never calls or reads is reconstructed only as far as the evidence goes; these places are
marked in the source and listed in [Reconstruction notes](RECONSTRUCTION_NOTES.md). Names are explained in
[Inferred names](INFERRED_NAMES.md), the organization in [Source layout](SOURCE_LAYOUT.md).

Defects of the original tool are part of the target and are reproduced, not fixed. No runtime testing or correction of original
behaviour is claimed.
