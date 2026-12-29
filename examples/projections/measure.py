"""Run at the companion root with two compilers built alongside lib/."""
from pathlib import Path
import argparse
import platform
import re
import statistics
import struct
import subprocess
import tempfile

if not __debug__:
    raise SystemExit("Run with Python assertions enabled. Unset PYTHONOPTIMIZE and omit -O.")


def text_size(path):
    # ELF64, little endian, ordinary section numbering on this target.
    raw = path.read_bytes()
    assert raw[:6] == b'\x7fELF\x02\x01'
    offset, = struct.unpack_from('<Q', raw, 40)
    stride, count, index = struct.unpack_from('<HHH', raw, 58)
    names, = struct.unpack_from('<Q', raw, offset + index * stride + 24)
    for i in range(count):
        start = offset + stride * i
        name, = struct.unpack_from('<I', raw, start)
        if raw.startswith(b'.text\x00', names + name):
            return struct.unpack_from('<Q', raw, start + 32)[0]
    raise ValueError('missing .text')


def frames(asm):
    result = {}
    for body in re.split(r'(?m)^(?=[A-Za-z_]\w*:\n)', asm):
        match = re.search(r'(?m)^    sub rsp, (\d+)$', body)
        if not match:
            continue
        name = body.split(':', 1)[0]
        # Adjacent full-slot moves through rax. Do not count incoming
        # parameter loads, arithmetic, movsb or byte-sized traffic.
        copies = re.findall(r'(?m)^    mov rax, QWORD PTR \[rbp - \d+\]\n'
                            r'    mov QWORD PTR \[rbp - \d+\], rax$', body)
        result[name] = (int(match[1]), len(copies), body.count('    rep movsb\n'))
    return result


def capture(*args):
    return subprocess.check_output(args, text=True)


def compare(args, tmp):
    fixtures = ['projections/graph', 'projections/model', 'projections/compact',
                'projections/snapshot', 'projections/nested', 'records/point']
    if args.integrated:
        fixtures += ['deps/main', 'numeric/scores', 'diff/fit']
    for fixture in fixtures:
        path = Path('examples') / (fixture + '.ava')
        library = path.stem in {'graph', 'model', 'compact', 'point'}
        flags = ['--as-library'] if library else []
        data = []
        for tool, folder in zip([args.before, args.after], tmp):
            obj = folder / (path.stem + '.o')
            asm = capture(tool, 'show', 'asm', path, *flags)
            ir = capture(tool, 'show', 'ir', path, *flags)
            subprocess.run([tool, 'emit', 'obj', path, obj, *flags], check=True)
            data.append((frames(asm), text_size(obj), ir, asm))
        (a, size_a, ir_a, old), (b, size_b, ir_b, new) = data
        assert a and a.keys() == b.keys() and ir_a == ir_b, fixture
        if path.stem in {'compact', 'snapshot'}:
            assert old == new, fixture
        changed = [name for name in a if a[name] != b[name]]
        def total(f, k):
            return sum(row[k] for row in f.values())
        print(f'{fixture} changed={len(changed)}/{len(a)} text={size_a}->{size_b}'
              f' frames={total(a,0)}->{total(b,0)} max={max(a.values())[0]}->{max(b.values())[0]}'
              f' pairs={total(a,1)}->{total(b,1)} movsb={total(a,2)}->{total(b,2)}')
        for name in sorted(changed, key=lambda n: b[n][0] - a[n][0])[:4]:
            print(' ', name, a[name], '->', b[name])
    if args.time:
        if (platform.system(), platform.machine()) != ('Linux', 'x86_64'):
            raise SystemExit('Time the emitted objects on Linux x86-64')
        for folder in tmp:
            objects = [folder / (x + '.o') for x in ('graph', 'model', 'compact')]
            subprocess.run(['cc', '-std=c17', '-O2', '-Wall', '-Wextra', '-Werror', '-pedantic',
                            '-no-pie', 'examples/projections/cost.c', *objects, '-o', folder/'bench'],
                           check=True)
        for index in (0, 1, 1, 0):
            samples = {}
            for line in capture(tmp[index]/'bench').splitlines():
                name, trial, n, elapsed, total = line.split()
                samples.setdefault(name, []).append(int(elapsed) / int(n))
            for name, values in samples.items():
                assert len(values) == 9
                print(('before', 'after')[index], name,
                      f'median={statistics.median(values):.3f}', *(f'{v:.3f}' for v in values))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('before')
    parser.add_argument('after')
    parser.add_argument('--integrated', action='store_true')
    parser.add_argument('--time', action='store_true')
    args = parser.parse_args()
    if Path(args.before).read_bytes() == Path(args.after).read_bytes():
        parser.error('identical compiler binaries. Build the preceding and current checkpoints.')
    with tempfile.TemporaryDirectory() as root:
        dirs = [Path(root)/name for name in ('before', 'after')]
        for directory in dirs:
            directory.mkdir()
        compare(args, dirs)
