"""Private, isolated relink: 5.1 -> stereo downmix (GitHub issue #15, patches/stereo-downmix.patch).

On a Windows output device with 2 channels the SDL driver downmixed the game's
5.1 frames with (FL + SL + 0.5 C) * 0.4, so stereo speakers and headphones
heard the fronts about 8 dB and the centre about 14 dB quieter than a 5.1
system would. The patch replaces that with L = FL + 0.707 C + 0.707 SL,
R = FR + 0.707 C + 0.707 SR (LFE dropped) and a soft limiter above 0.8, and
adds one log line naming the output channel count.

Parent: the 0.9.3b runtime, out/release-runtime-0.9-v2/rexruntime.dll
(B665A892..., unscrubbed; Make-Release scrubs it into the shipped D40A8F36...),
linked by tools/Build-RuntimeV2.py in out/cpu-v2-20261203/runtime-v2-optA.
conversion.h is a header with inline functions and only sdl_audio_driver.cpp
includes it, so only that object is replaced; every other object and library,
including the wmapro_flush raw-XMA decoder and the XMA start latency objects,
stays as linked. Checks before patching:
  1. the unmodified source, compiled with the object's recorded command
     (x86-64-v2, toolchain from its .cmd), equals the linked object apart from
     the COFF time stamp;
  2. relinking the parent's link command unchanged reproduces the parent DLL
     apart from the PE header time stamp.
Never overwrites the parent, the SDK trees or the optA stage.

Run in the x64 developer environment (vcvars64). Output: --out (default
out/stereo-downmix-runtime-20261222); refuses to reuse an existing rexruntime.dll.
"""
import argparse
import hashlib
import json
import os
import shlex
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT if (ROOT/'out/cpu-v2-20261203').is_dir() else ROOT.parents[1]
sys.path.insert(0, str(ROOT/'tools'))
import stereo_downmix_sources as edits  # noqa: E402

FROZEN = Path.home()/'OneDrive'/'Desktop'/'rexglue-sdk-0.9.0'
OPTA = PROJECT/'out/cpu-v2-20261203/runtime-v2-optA'
PARENT = PROJECT/'out/release-runtime-0.9-v2/rexruntime.dll'
PARENT_SHA = 'b665a892b4b20ca26da9559998bcf3d353a0d9e56d0e61b81dc953339ed3dd9f'
OBJ_NAME = 'build_win-amd64_src_audio_CMakeFiles_rexaudio.dir_Release_sdl_sdl_audio_driver.cpp'
CLANG = Path('C:/Program Files/LLVM/bin/clang++.exe')
MSVC_NEW = os.path.normpath('Microsoft Visual Studio/18/Community/VC/Tools/MSVC/14.51.36231')
MSVC_OLD = os.path.normpath('Microsoft Visual Studio/2022/Community/VC/Tools/MSVC/14.44.35207')

sha = lambda p: hashlib.sha256(Path(p).read_bytes()).hexdigest()
norm = lambda p: str(p).replace('\\', '/')


def same_but_timestamp(a, b):
    x, y = Path(a).read_bytes(), Path(b).read_bytes()
    return len(x) == len(y) and x[:4] == y[:4] and x[8:] == y[8:]


def same_but_pe_timestamp(a, b):
    x, y = Path(a).read_bytes(), Path(b).read_bytes()
    t = int.from_bytes(x[0x3C:0x40], 'little') + 8  # IMAGE_FILE_HEADER.TimeDateStamp
    return len(x) == len(y) and x[:t] == y[:t] and x[t + 4:] == y[t + 4:]


def msvc_env(toolchain):
    env = {k.upper(): v for k, v in os.environ.items()}
    if MSVC_NEW not in env.get('INCLUDE', ''):
        raise RuntimeError('Run in the x64 developer environment (INCLUDE does not name MSVC 14.51)')
    if toolchain == '14.44-stl':
        for var in ('INCLUDE', 'LIB', 'EXTERNAL_INCLUDE'):
            if var in env:
                env[var] = env[var].replace(MSVC_NEW, MSVC_OLD)
    elif toolchain == '14.44':
        env = {k: v.replace(MSVC_NEW, MSVC_OLD) for k, v in env.items()}
        env['VCTOOLSVERSION'] = Path(MSVC_OLD).name
    elif toolchain != '14.51':
        raise ValueError(toolchain)
    return env


def run(cmd, log, env):
    r = subprocess.run(cmd, capture_output=True, text=True, env=env)
    Path(log).write_text(r.stdout + r.stderr, encoding='utf-8')
    if r.returncode:
        raise RuntimeError(f'{cmd[0]} failed ({r.returncode}), see {log}')


def compile_obj(args, target, rsp, env):
    rsp.write_text(subprocess.list2cmdline([norm(a) for a in args]), encoding='utf-8')
    run([str(CLANG), '@' + str(rsp)], target.with_suffix('.log'), env)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', type=Path, default=PROJECT/'out/stereo-downmix-runtime-20261222')
    a = ap.parse_args()
    out = a.out.resolve()
    if (out/'rexruntime.dll').exists():
        raise SystemExit(f'{out/"rexruntime.dll"} exists; choose another --out')
    (out/'objects').mkdir(parents=True, exist_ok=True)
    report = {'parent': norm(PARENT)}

    if sha(PARENT) != PARENT_SHA or sha(OPTA/'rexruntime.dll') != PARENT_SHA:
        raise SystemExit('Parent runtime hash mismatch')

    # Recorded compile command of the linked object.
    cmd_text = (OPTA/'objects/v2'/(OBJ_NAME + '.cmd')).read_text()
    command, _, comment = cmd_text.partition(' # toolchain ')
    toolchain = comment.strip() or '14.51'
    args = shlex.split(command)
    linked_obj = OPTA/'objects/v2'/(OBJ_NAME + '.obj')
    i = args.index('-o')
    src_index = args.index('-c') + 1
    source = Path(args[src_index])
    if norm(source).lower() != norm(FROZEN/'src/audio/sdl/sdl_audio_driver.cpp').lower():
        raise SystemExit(f'Unexpected source {source}')
    env = msvc_env(toolchain)
    report['toolchain'] = toolchain

    # 1. Unmodified rebuild must equal the linked object.
    check = out/'objects/unmodified.obj'
    args_check = list(args)
    args_check[i + 1] = norm(check)
    compile_obj(args_check, check, out/'objects/unmodified.rsp', env)
    if not same_but_timestamp(check, linked_obj):
        raise SystemExit('Unmodified sdl_audio_driver.cpp does not rebuild the linked object')
    report['unmodified_rebuild'] = 'identical apart from the COFF time stamp'
    report['linked_object_sha256'] = sha(linked_obj)

    # 2. Patched sources: header overlay first on the include path, patched .cpp copy.
    overlay = out/'src'
    for rel, fn in (('include/rex/audio/conversion.h', edits.patch_conversion_h),
                    ('src/audio/sdl/sdl_audio_driver.cpp', edits.patch_sdl_audio_driver)):
        original = (FROZEN/rel).read_bytes()
        report.setdefault('sources', {})[rel] = sha(FROZEN/rel)
        dest = overlay/rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(fn(original.decode()).encode())
    new_obj = out/'objects'/(OBJ_NAME + '.obj')
    args_new = list(args)
    args_new[i + 1] = norm(new_obj)
    args_new[src_index] = norm(overlay/'src/audio/sdl/sdl_audio_driver.cpp')
    first_inc = next(k for k, x in enumerate(args_new) if x.startswith('-I'))
    args_new.insert(first_inc, '-I' + norm(overlay/'include'))
    compile_obj(args_new, new_obj, out/'objects/patched.rsp', env)
    report['patched_object_sha256'] = sha(new_obj)

    # 3. Relink: first the parent command unchanged (must reproduce the parent), then with the new object.
    link_args = shlex.split((OPTA/'link-rexruntime.dll.rsp').read_text(), posix=False)
    link_args = [x[1:-1] if len(x) > 1 and x[0] == x[-1] == '"' else x for x in link_args]
    linked_key = norm(linked_obj).lower()
    if sum(norm(x).lower() == linked_key for x in link_args) != 1:
        raise SystemExit('Object not found once in the parent link command')

    def relink(tag, obj):
        d = out if tag == 'new' else out/'relink-check'
        d.mkdir(exist_ok=True)
        new = []
        for x in link_args:
            p = norm(x)
            low = p.lower()
            if low == linked_key:
                new.append(norm(obj))
            elif low.startswith('/implib:'):
                new.append('/implib:' + norm(d/'rexruntime.lib'))
            elif low.startswith('/pdb:'):
                new.append('/pdb:' + norm(d/'rexruntime.pdb'))
                if tag != 'new':  # keep the parent's embedded PDB path so the bytes can match
                    new += ['-Xlinker', '/pdbaltpath:' + p[5:]]
            elif low.endswith('/rexruntime.dll'):
                new.append(norm(d/'rexruntime.dll'))
            else:
                new.append(p)
        rsp = d/'link-rexruntime.dll.rsp'
        rsp.write_text(subprocess.list2cmdline(new), encoding='utf-8')
        run([str(CLANG), '@' + str(rsp)], d/'link-rexruntime.dll.log', msvc_env('14.51'))
        return d/'rexruntime.dll'

    check_dll = relink('check', linked_obj)
    report['relink_check_sha256'] = sha(check_dll)
    if not same_but_pe_timestamp(check_dll, PARENT):
        raise SystemExit(f'Unchanged relink gives {sha(check_dll)}, not the parent {PARENT_SHA}')
    report['relink_check'] = 'unchanged link command reproduces the parent DLL apart from the PE time stamp'
    dll = relink('new', new_obj)
    report['rexruntime_sha256'] = sha(dll)
    for n in ('TracyClient.dll', 'rexgpu-xenos.dll'):
        report[n] = sha(PROJECT/'out/release-runtime-0.9-v2'/n)
    (out/'build-manifest.json').write_text(json.dumps(report, indent=1), encoding='utf-8')
    print(json.dumps(report, indent=1))


if __name__ == '__main__':
    main()
