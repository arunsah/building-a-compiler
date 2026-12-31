"""Compare both Ava executions with integers and exact rational arithmetic."""
from fractions import Fraction
import os
from pathlib import Path
import platform
from random import Random
import subprocess
from tempfile import TemporaryDirectory

FORMATS = [('f16', 10, 5), ('bf16', 7, 8), ('f32', 23, 8), ('f64', 52, 11), ('f128', 112, 15)]
TWO = Fraction(2)


def unpack(bits, f, e):
    bias = (1 << (e-1)) - 1
    field = (bits >> f) & ((1 << e)-1)
    assert field < (1 << e) - 1
    significand = (bits & ((1 << f)-1)) + ((1 << f) if field else 0)
    sign = -1 if bits >> (f + e) else 1
    return sign * significand * TWO**(max(1, field) - bias - f)


def encode(value, f, e):
    if not value:
        return 0
    sign = int(value < 0) << (f + e)
    value = abs(value)
    bias = (1 << (e-1)) - 1
    exponent = value.numerator.bit_length() - value.denominator.bit_length()
    if TWO**exponent > value:
        exponent -= 1
    exponent = max(exponent, 1 - bias)
    # Python's Fraction.__round__ uses the exact remainder and ties to even.
    kept = round(value / TWO**(exponent - f))
    return sign | min(((1 << e) - 1) << f, ((exponent + bias - 1) << f) + kept)


def cases(fmt, rng):
    name, f, e = fmt
    top = ((1 << e) - 1) << f
    one = ((1 << (e-1)) - 1) << f
    pairs = [(1, 1), (1, 2), (1 << f, 1), (top-1, one+1), (one, one-1),
             (one+1, one), (one, one-((f+1) << f)), (one, top-1), (one-1, one-1)]
    for i in range(11):
        pairs.append(tuple(rng.randrange(1, top) | (rng.getrandbits(1) << (f+e)) for _ in range(2)))
    for a, b in pairs:
        x, y = unpack(a, f, e), unpack(b, f, e)
        left, right = f'{name}.from_bits({a:#x})', f'{name}.from_bits({b:#x})'
        for op, exact in [('+', x + y), ('-', x - y), ('*', x * y), ('/', x / y)]:
            yield f'({left} {op} {right})', encode(exact, f, e)
        for target, frac, exp in FORMATS:
            yield f'({left} as {target})', encode(x, frac, exp)
    for digits in ['1.0004883', '1.00390625', '1.000000059604644775390625',
                   '1.00000005960464477539062500000000000001', '6.103515625e-5',
                   '1.17549435082228750796873653722224568e-38', '1e-45', '5e-324',
                   '3.36210314311209350626267781732175260e-4932', '6e-4966',
                   '1.0000000000000000000000000000000000962964972193617926527988971292463659269041']:
        yield f'{digits}{name}', encode(Fraction(digits), f, e)


if __name__ == '__main__':
    ava = os.getenv('AVA', './ava')
    native = (platform.system(), platform.machine()) == ('Linux', 'x86_64')
    count = 0
    with TemporaryDirectory() as tmp:
        for fmt in FORMATS:
            checks = list(cases(fmt, Random(42)))
            count += len(checks)
            # Bound each generated function's frame independently of the suite size.
            for i in range(0, len(checks), 40):
                part = checks[i:i+40]
                src = Path(tmp) / f'{fmt[0]}_{i}.ava'
                src.write_text('fn main() -> i32 {\n' + ''.join(
                    f'    if {expr}.to_bits() != {want:#x} {{ return {j+1} }}\n'
                    for j, (expr, want) in enumerate(part)) + '    42\n}\n')
                result = int(subprocess.check_output([ava, 'eval', src]))
                if result != 42:
                    raise SystemExit(f'{src.name} interpreter {result}: {part[result-1]}')
                exe = src.with_suffix('')
                subprocess.run([ava, 'build', src, exe], check=True)
                if native:
                    exe.chmod(0o700)
                    result = subprocess.run([exe]).returncode
                    if result != 42:
                        raise SystemExit(f'{src.name} native {result}: {part[result-1]}')
    print(f'ok — {count} exact rounding checks (native {native})')
