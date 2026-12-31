"""Generate independent fixed-width checks. Python is needed only for this test."""
import os
from pathlib import Path
import platform
import random
import subprocess
import tempfile


def signed(n, width):
    top = 1 << (width - 1)
    return ((n + top) % (2 * top)) - top


def cases(width, sign, rng):
    mask = (1 << width) - 1
    interpret = (lambda n: signed(n, width)) if sign else (lambda n: n & mask)
    family = 'Int' if sign else 'UInt'
    yield f'fn main() -> i32 {{'
    for i in range(4):
        left = interpret(rng.getrandbits(width))
        right = interpret(rng.getrandbits(width - (width // 2 if i == 0 else 0))) or 1
        q = (abs(left) // abs(right)) * (-1 if left * right < 0 else 1)
        a, b = f'a{i}', f'b{i}'
        yield f'    let {a}: {family}[{width}] = {left}'
        yield f'    let {b}: {family}[{width}] = {right}'
        ops = [('+', left + right), ('-', left - right), ('*', left * right),
               ('/', q), ('%', left - q * right), ('&', left & right),
               ('|', left | right), ('^', left ^ right)]
        for j, (op, value) in enumerate(ops):
            yield f'    if ({a} {op} {b}) != {interpret(value)} {{ return {j+1} }}'
        for k in [0, 1, 63, 64, 65, width-1]:
            yield f'    if ({a} << {k}) != {interpret(left << k)} {{ return 9 }}'
            yield f'    if ({a} >> {k}) != {left >> k} {{ return 10 }}'
        yield f'    if ({a} < {b}) != {str(left < right).lower()} {{ return 11 }}'
    yield '    42'
    yield '}'


if __name__ == '__main__':
    ava = os.getenv('AVA', './ava')
    rng = random.Random(41)
    native = (platform.system(), platform.machine()) == ('Linux', 'x86_64')
    with tempfile.TemporaryDirectory() as tmp:
        for bits in [128, 192, 256, 384, 512, 1024]:
            for sign in [False, True]:
                program = Path(tmp) / f'n{bits}_{int(sign)}.ava'
                program.write_text('\n'.join(cases(bits, sign, rng)) + '\n')
                answer = subprocess.check_output([ava, 'eval', program], text=True).strip()
                if answer != '42':
                    raise SystemExit(f'{program.name} check {answer} failed')
                output = program.with_suffix('')
                subprocess.run([ava, 'build', program, output], check=True)
                if native:
                    output.chmod(0o700)
                    status = subprocess.run([output]).returncode
                    if status != 42:
                        raise SystemExit(f'{program.name} native check {status} failed')
    print(f'ok — 48 operand pairs, 1008 comparisons (native {native})')
