#!/usr/bin/env python3
"""Build cod2map with the pinned VC7.1 compiler. Never execute the resulting image."""
from __future__ import annotations

import argparse
import contextlib
import datetime
import hashlib
import json
import os
from pathlib import Path, PureWindowsPath
import shlex
import shutil
import subprocess
import sys
import time
import uuid

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(HERE))
from stamp_meta import apply_policy, metadata_offsets

HIDDEN = 0x08004000 if os.name == 'nt' else 0


def sha(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        for chunk in iter(lambda: f.read(1048576), b''):
            h.update(chunk)
    return h.hexdigest()


def input_path(root, relative):
    """Find Windows SDK/tool files on case-sensitive Wine hosts as well."""
    path = root
    for part in Path(relative).parts:
        candidate = path / part
        if not candidate.exists() and path.is_dir():
            matches = [p for p in path.iterdir() if p.name.lower() == part.lower()]
            if len(matches) == 1:
                candidate = matches[0]
        path = candidate
    return path


def record(path, value):
    path.write_text(json.dumps(value, indent=2) + '\n', encoding='utf-8')


def output_path(path):
    path = path.resolve()
    if not path.is_relative_to(HERE) or path == HERE:
        raise ValueError('Output directories must be inside ' + str(HERE))
    return path


def verify_files(root, files):
    for name, expected in files.items():
        path = input_path(root, name)
        if not path.is_file() or sha(path) != expected:
            raise ValueError('Pinned input missing or different: ' + str(path))


def run(command, cwd, env, log, timeout=600):
    start = time.monotonic()
    done = subprocess.run(command, cwd=cwd, env=env, stdin=subprocess.DEVNULL,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          creationflags=HIDDEN, timeout=timeout)
    text = done.stdout.decode('mbcs' if os.name == 'nt' else 'utf-8', 'replace')
    log.write_text(text, encoding='utf-8')
    result = dict(command=command, cwd=str(cwd), exit=done.returncode,
                  seconds=round(time.monotonic() - start, 3))
    record(log.with_suffix('.json'), result)
    if done.returncode:
        raise RuntimeError('Tool failed (%d): %s\n%s' % (done.returncode, log, text[-12000:]))
    return result


def normalized_target(path):
    return os.path.normcase(os.path.normpath(str(path).removeprefix('\\\\?\\')))


@contextlib.contextmanager
def existing_project_link(link):
    """Explicit opt-in: read through this project's existing link; never alter it."""
    expected = (ROOT / 'src').resolve()
    if not os.path.lexists(link) or not os.path.islink(link) and os.name != 'nt':
        raise RuntimeError('Expected an existing project junction: ' + str(link))
    try:
        target = os.readlink(link)
    except OSError as error:
        raise RuntimeError('Existing path is not a directory link: ' + str(link)) from error
    if os.name == 'nt' and normalized_target(target) != normalized_target(Path(ROOT.anchor) / 'trees'):
        raise RuntimeError('Existing junction is not the documented project drive/trees alias: ' + str(link))
    if (link / 'cod2src').resolve() != expected:
        raise RuntimeError('Existing junction does not lead to this project: ' + str(link))
    try:
        yield link
    finally:
        if os.readlink(link) != target or (link / 'cod2src').resolve() != expected:
            raise RuntimeError('Existing project junction changed during compilation: ' + str(link))


@contextlib.contextmanager
def owned_link(link, target, wine=False):
    """Refuse every pre-existing link or directory; remove only our unchanged link."""
    if os.path.lexists(link):
        raise RuntimeError('Refusing existing %s; it is not owned by this build' % link)
    if wine:
        link.symlink_to(target, target_is_directory=True)
    else:
        done = subprocess.run(['cmd.exe', '/d', '/c', 'mklink', '/J', str(link), str(target)],
                              capture_output=True, creationflags=HIDDEN)
        if done.returncode:
            raise RuntimeError('Cannot create guarded junction: ' + done.stdout.decode('mbcs', 'replace'))
    expected = normalized_target(target)
    try:
        if normalized_target(os.readlink(link)) != expected:
            raise RuntimeError('New junction has an unexpected target: ' + str(link))
        yield link
    finally:
        if os.path.lexists(link):
            if normalized_target(os.readlink(link)) != expected:
                raise RuntimeError('Junction ownership changed; leaving it untouched: ' + str(link))
            if wine:
                link.unlink()
            else:
                os.rmdir(link)  # Remove only the directory junction, never its target.


def subst_mappings():
    result = subprocess.run(['subst.exe'], capture_output=True, text=True, creationflags=HIDDEN, check=True)
    return {line[:2].upper(): line.split('=>', 1)[1].strip()
            for line in result.stdout.splitlines() if '=>' in line}


@contextlib.contextmanager
def stage_drive(stage, wine_prefix=None):
    if wine_prefix is not None:
        devices = wine_prefix / 'dosdevices'
        if not devices.is_dir() or not (wine_prefix / 'drive_c').is_dir():
            raise ValueError('Use an existing Wine prefix with dosdevices and drive_c')
        drive = next((letter for letter in 'wvutsrqponm' if not os.path.lexists(devices / (letter + ':'))), None)
        if drive is None:
            raise RuntimeError('No free Wine staging drive')
        with owned_link(devices / (drive + ':'), stage, wine=True):
            yield drive.upper() + ':', wine_prefix / 'drive_c/trees'
        return
    import ctypes
    mask = ctypes.windll.kernel32.GetLogicalDrives()
    drive = next((letter + ':' for letter in 'WVUTSRQPONM' if not mask & (1 << (ord(letter) - 65))), None)
    if drive is None:
        raise RuntimeError('No free drive for source staging')
    subprocess.run(['subst.exe', drive, str(stage)], check=True, creationflags=HIDDEN, capture_output=True)
    try:
        yield drive, Path('C:/trees')
    finally:
        current = subst_mappings().get(drive)
        if current is None or normalized_target(current) != normalized_target(stage):
            raise RuntimeError('Staging drive changed; leaving it untouched: ' + drive)
        subprocess.run(['subst.exe', drive, '/D'], check=True, creationflags=HIDDEN, capture_output=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--vc7', type=Path, required=True, help='Visual C++ 7.1 (13.10.3077) Vc7 folder; files are SHA-256 pinned')
    ap.add_argument('--sdk', type=Path, required=True, help='Windows SDK root containing Include/')
    ap.add_argument('--dxsdk', type=Path, required=True, help='DirectX 9 SDK (Summer 2004) folder with Include/d3dx9.h')
    ap.add_argument('--link-sdk', type=Path, required=True, help='Folder with lib/user32.lib, gdi32.lib, d3dx9.lib (see build/README.md)')
    ap.add_argument('--out', type=Path, default=HERE / 'out/cod2map')
    ap.add_argument('--identical', action='store_true', help='Restore only documented PE metadata; require exact SHA-256')
    ap.add_argument('--strict-sources', action='store_true', help='Require admitted source/header hashes before compilation')
    ap.add_argument('--link-only', action='store_true', help='Relink existing objects in OUT/obj (diagnostic, not a cold build)')
    ap.add_argument('--only', action='append', metavar='SOURCE', help='Recompile selected manifest sources, then relink existing objects (not a cold build)')
    ap.add_argument('--reuse-project-junction', action='store_true', help='Explicitly reuse an existing C:\\trees only when it resolves to this project; never alter/remove it')
    ap.add_argument('--wine', nargs='?', const='wine', help='Wine command; implicit on non-Windows hosts')
    ap.add_argument('--wine-prefix', type=Path)
    args = ap.parse_args()
    manifest_path = HERE / 'sources/cod2map.json'
    manifest = json.loads(manifest_path.read_bytes())
    known = {u['source'] for u in manifest['translation_units']}
    if args.only and (set(args.only) - known or args.link_only):
        ap.error('--only requires manifest source names and cannot accompany --link-only')
    selected_units = [u for u in manifest['translation_units'] if not args.only or u['source'] in args.only]
    if manifest['toolchain']['files'].get('bin/cl.exe') != '2ecf86a3edfd3deae498e08298e210e984537ce9e11759930561e43f40bd2515':
        raise ValueError('Manifest must pin VC7.1 13.10.3077')
    roots = {name: getattr(args, name).resolve() for name in ('vc7', 'sdk', 'dxsdk', 'link_sdk')}
    verify_files(roots['vc7'], manifest['toolchain']['files'])
    verify_files(roots['sdk'], manifest['sdk_files'])
    verify_files(roots['dxsdk'], manifest['dxsdk_files'])
    for name, files in manifest.get('library_files', {}).items():
        verify_files(ROOT if name == 'project' else roots[name], files)
    source_files = {u['source']: u['source_sha256'] for u in manifest['translation_units']}
    source_files.update(manifest['source_headers'])
    actual_sources = {name: sha(ROOT / name) for name in source_files}
    if args.strict_sources and actual_sources != source_files:
        raise ValueError('Sources differ from the admitted manifest: ' + ', '.join(n for n in source_files if actual_sources[n] != source_files[n]))
    out = output_path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    objdir = out / 'obj'; objdir.mkdir(exist_ok=True)
    work = out / ('run_' + datetime.datetime.now().strftime('%Y%m%d_%H%M%S') + '_' + uuid.uuid4().hex[:8])
    work.mkdir()
    env = os.environ.copy()
    for name in ('CL', '_CL_', 'LINK', '_LINK_', 'INCLUDE', 'LIB', 'LIBPATH'):
        env.pop(name, None)
    env['PATH'] = os.pathsep.join([str(roots['vc7'] / 'bin'), str(roots['vc7'].parent / 'Common7/IDE'), env.get('PATH', '')])
    wine = shlex.split(args.wine or 'wine') if args.wine or os.name != 'nt' else []
    prefix = (args.wine_prefix or Path(env.get('WINEPREFIX', str(Path.home() / '.wine')))).resolve() if wine else None
    c_link = prefix / 'drive_c/trees' if wine else Path('C:/trees')
    if not args.link_only and any(u['cdrive'] for u in selected_units) and os.path.lexists(c_link):
        if not args.reuse_project_junction:
            raise RuntimeError('Refusing existing %s; it is not owned by this build' % c_link)
        with existing_project_link(c_link):
            pass  # Validate explicit reuse before any compile starts.
    if wine:
        env['WINEPREFIX'] = str(prefix)
    def win(path):
        if not wine:
            return str(path)
        result = subprocess.run([*wine[:-1], 'winepath', '-w', str(path)], env=env, capture_output=True, text=True)
        if result.returncode:
            raise RuntimeError('winepath failed for ' + str(path))
        return result.stdout.strip()
    tool = lambda name: [*wine, win(input_path(roots['vc7'], 'bin/' + name))]
    receipt = dict(manifest_sha256=sha(manifest_path), admitted_stage=manifest['admitted_stage'],
                   cold=not args.link_only and not args.only, selected_sources=args.only,
                   requested_project_junction_reuse=args.reuse_project_junction,
                   source_hashes=actual_sources, tools=manifest['toolchain'],
                   started=datetime.datetime.now().astimezone().isoformat(), compiles=[])
    if not args.link_only:
        stage = work / 'stage'
        tree = stage / 'trees/cod2src'
        shutil.copytree(ROOT / 'src', tree)
        verify_files(stage, {'trees/cod2src/' + n.removeprefix('src/'): h for n, h in actual_sources.items()})
        with stage_drive(stage, prefix) as (drive, c_link):
            for index, unit in enumerate(selected_units, 1):
                rel = Path(unit['source']).relative_to('src')
                private = work / unit['obj']; private.mkdir()
                logical_tree = drive + '\\trees\\cod2src'
                flags = manifest['compile_flag_sets'][unit['flags']]
                values = {k: win(v) for k, v in roots.items()}
                values.update(tree=logical_tree, tu_dir=str(PureWindowsPath(rel.parent)))
                includes = ['/I' + value.format(**values).replace('/', '\\') for value in manifest['include_order']]
                command = [*tool('cl.exe'), *flags, *includes, '/Fo' + win(objdir / unit['obj']),
                           '/Fd' + win(private / 'compiler.pdb')]
                if '/YX' in flags:
                    command.append('/Fp' + win(private / 'auto.pch'))
                command.append(unit['compile_path'])
                compile_env = env.copy()
                if '/YX' not in flags:
                    compile_env['TMP'] = compile_env['TEMP'] = win(private)
                cwd = tree / rel.parent if wine else Path(logical_tree) / rel.parent
                print('[%d/%d] %s' % (index, len(selected_units), unit['source']), flush=True)
                with contextlib.ExitStack() as stack:
                    reused = False
                    if unit['cdrive']:
                        if args.reuse_project_junction and os.path.lexists(c_link):
                            stack.enter_context(existing_project_link(c_link))
                            reused = True
                        else:
                            stack.enter_context(owned_link(c_link, stage / 'trees', wine=bool(wine)))
                        cwd = c_link / 'cod2src' / rel.parent
                    result = run(command, cwd, compile_env, private / 'compile.log')
                    result['reused_project_junction'] = reused
                    receipt['compiles'].append(result)
                    if unit['cdrive'] and args.reuse_project_junction:
                        verify_files(ROOT, actual_sources)
                pch = private / 'auto.pch'
                if pch.exists():
                    pch.unlink()
    objects = [objdir / u['obj'] for u in manifest['translation_units']]
    if not all(p.is_file() for p in objects):
        raise ValueError('Missing link input in ' + str(objdir))
    paths = {k: win(v) for k, v in roots.items()}
    response = list(manifest['link_flags'])
    response += ['/PDB:' + win(out / 'cod2map.pdb'), '/OUT:' + win(out / 'cod2map.exe'), '/MAP:' + win(out / 'cod2map.map')]
    response += ['/LIBPATH:' + pattern.format(**paths) for pattern in manifest['library_dirs']]
    response += [win(p) for p in objects]
    response += [win(ROOT / name) if '/' in name else name for name in manifest['libraries']]
    rsp = out / 'link.rsp'
    rsp.write_text('\n'.join('"' + value + '"' if ' ' in value else value for value in response) + '\n', encoding='ascii')
    print('Linking %d objects' % len(objects), flush=True)
    receipt['link'] = run([*tool('link.exe'), '@' + win(rsp)], out, env, out / 'link.log')
    raw = out / 'cod2map.exe'
    receipt['raw_sha256'] = sha(raw)
    receipt['object_hashes'] = {p.name: sha(p) for p in objects}
    if args.identical:
        before = raw.read_bytes()
        after = apply_policy(before, manifest['metadata'])
        changes = {i for i, (a, b) in enumerate(zip(before, after)) if a != b}
        if len(before) != len(after) or not changes <= metadata_offsets(before):
            raise RuntimeError('Metadata restoration changed an unauthorized byte')
        image = out / 'cod2map_identical.exe'
        image.write_bytes(after)
        digest = sha(image)
        receipt.update(identical_sha256=digest, expected_sha256=manifest['original_sha256'],
                       metadata_bytes_changed=len(changes), identical=digest == manifest['original_sha256'])
        print('SHA-256 ' + digest, flush=True)
    receipt['finished'] = datetime.datetime.now().astimezone().isoformat()
    record(out / 'build_receipt.json', receipt)
    print('Receipt: ' + str(out / 'build_receipt.json'), flush=True)
    if args.identical and not receipt['identical']:
        raise RuntimeError('Image differs from the original; no code or data bytes were patched')
    if args.identical:
        print('IDENTICAL (literal SHA-256)', flush=True)


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        print('ERROR: ' + str(error), file=sys.stderr, flush=True)
        sys.exit(1)
