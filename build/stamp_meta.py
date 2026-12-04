"""Read and restore only PE timestamps and RSDS GUID/age; never execute an image."""
from __future__ import annotations
import argparse
import json
from pathlib import Path
import struct

def locate(data):
    if data[:2] != b'MZ':
        raise ValueError('Expected a PE32 image')
    pe, = struct.unpack_from('<I', data, 0x3c)
    if data[pe:pe + 4] != b'PE\0\0':
        raise ValueError('Invalid PE signature')
    sections, = struct.unpack_from('<H', data, pe + 6)
    opt_size, = struct.unpack_from('<H', data, pe + 20)
    opt = pe + 24
    if struct.unpack_from('<H', data, opt)[0] != 0x10b:
        raise ValueError('Expected PE32 optional header')
    table = []
    for i in range(sections):
        vsize, rva, size, offset = struct.unpack_from('<IIII', data, opt + opt_size + 40 * i + 8)
        table.append((rva, max(vsize, size), offset))
    def fileoff(rva):
        for start, size, offset in table:
            if start <= rva < start + size:
                return offset + rva - start
        raise ValueError('Debug RVA is outside the PE sections')
    debug_rva, debug_size = struct.unpack_from('<II', data, opt + 96 + 6 * 8)
    debug = []
    for i in range(debug_size // 28):
        offset = fileoff(debug_rva) + i * 28
        kind, size, _, pointer = struct.unpack_from('<IIII', data, offset + 12)
        if pointer + size > len(data):
            raise ValueError('Debug record is outside the file')
        debug.append(dict(offset=offset, type=kind, size=size, pointer=pointer))
    cv = [d for d in debug if d['type'] == 2]
    if len(cv) != 1 or data[cv[0]['pointer']:cv[0]['pointer'] + 4] != b'RSDS':
        raise ValueError('Expected exactly one RSDS debug record')
    return pe + 8, debug, cv[0]['pointer']

def extract_policy(data):
    timestamp, _, cv = locate(data)
    return dict(timestamp=struct.unpack_from('<I', data, timestamp)[0],
                rsds_guid_hex=data[cv + 4:cv + 20].hex(),
                rsds_age=struct.unpack_from('<I', data, cv + 20)[0])

def apply_policy(data, policy):
    timestamp, debug, cv = locate(data)
    guid = bytes.fromhex(policy['rsds_guid_hex'])
    if len(guid) != 16:
        raise ValueError('RSDS GUID must contain 16 bytes')
    out = bytearray(data)
    struct.pack_into('<I', out, timestamp, policy['timestamp'])
    for entry in debug:
        struct.pack_into('<I', out, entry['offset'] + 4, policy['timestamp'])
    out[cv + 4:cv + 20] = guid
    struct.pack_into('<I', out, cv + 20, policy['rsds_age'])
    return bytes(out)

def metadata_offsets(data):
    timestamp, debug, cv = locate(data)
    return set(range(timestamp, timestamp + 4)) | {i for d in debug for i in range(d['offset'] + 4, d['offset'] + 8)} | set(range(cv + 4, cv + 24))

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('action', choices=['extract', 'apply'])
    ap.add_argument('--input', type=Path, required=True)
    ap.add_argument('--policy', type=Path)
    ap.add_argument('--output', type=Path)
    args = ap.parse_args()
    data = args.input.read_bytes()
    if args.action == 'extract':
        print(json.dumps(extract_policy(data), indent=2))
        return
    if args.policy is None or args.output is None:
        ap.error('apply requires --policy and --output')
    if args.input.resolve() == args.output.resolve():
        ap.error('the stamped copy must have a different output path')
    args.output.write_bytes(apply_policy(data, json.loads(args.policy.read_text())))

if __name__ == '__main__':
    main()
