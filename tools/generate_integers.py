"""Regenerate the integer adapters. Ordinary builds need only the Ava files.

The current compiler cannot write a single impl over primitive signedness
and width. Keep policies in one template and word algorithms in Ava.
"""
from pathlib import Path

CORE = Path(__file__).resolve().parents[1] / 'lib' / 'core'
MARKER = '// Generated below by tools/generate_integers.py.\n'
IMPORT = '''import "./integer_ops.ava" { ArithmeticError, ConversionError, FieldError, ParseError, Integer, integer_fits, integer_digits }
import "./text.ava" { str }
'''


def methods(name, size, signed):
    wide = size is None
    bits = 'Bits' if wide else str(size)
    count = 'Bits / 8' if wide else str(size // 8)
    head = 'impl[const Bits: usize]' if wide else 'impl'
    typ = name + '[Bits]' if wide else name
    unsigned = 'UInt[Bits]' if wide else 'u' + name[1:]
    twice = ('Int' if signed else 'UInt') + '[Bits * 2]' if wide else (
        ('i' if signed else 'u') + str(size * 2))
    difference = 'Int[Bits * 2]' if wide else 'i' + str(size * 2)
    negative = 'self < 0' if signed else 'false'
    extension = 'if self < 0 { ~0u64 } else { 0u64 }' if signed else '0'
    word = 'self.words[index]' if wide else 'self as u64'
    words = 'Bits / 64' if wide else '1'
    make = '''var words: [Bits / 64]u64 = 0
        for i in 0..words.len() { words[i] = value.word(i) }
        Self { words }''' if wide else 'value.word(0) as ' + name
    flag = 'true' if signed else 'false'
    lines = [f'''
{head} Integer for {typ} {{
    fn integer_bits(self: &Self) -> usize {{ {bits} }}
    fn negative(self: &Self) -> bool {{ {negative} }}
    fn word(self: &Self, index: usize) -> u64 {{
        if index < {words} {{ return {word} }}
        {extension}
    }}
}}

{head} {typ} {{''']
    if wide:
        minimum = 'Self.from_unsigned(1) << (Bits - 1)' if signed else '0'
        maximum = '~Self.MIN'
    else:
        minimum = str(-(1 << (size - 1))) if signed else '0'
        maximum = str((1 << (size - signed)) - 1)
        lines += [f'    pub const BITS: usize = {bits}', f'    pub const BYTES: usize = {count}']
    lines.append(f'    pub const MIN: Self = {minimum}')
    if name != 'i32':  # The original associated constant is in integers.ava.
        lines.append(f'    pub const MAX: Self = {maximum}')
    lines += [f'''
    fn converted[T: Integer](value: T) -> Self {{
        {make}
    }}

    pub fn from[T: Integer](value: T) -> Self {{ Self.converted(value) }}
    pub fn try_from[T: Integer](value: T) -> Result[Self, ConversionError] {{
        if not integer_fits(value, {bits}, {flag}) {{ return Result.Err(ConversionError.OutOfRange) }}
        Result.Ok(Self.converted(value))
    }}
    pub fn saturating_from[T: Integer](value: T) -> Self {{
        if integer_fits(value, {bits}, {flag}) {{ return Self.converted(value) }}
        if value.negative() {{ Self.MIN }} else {{ Self.MAX }}
    }}

    pub fn parse(text: str, base: u64 = 10) -> Result[Self, ParseError] {{
        Result.Ok(Self.from_le_bytes(integer_digits[{count}](text, base, {flag}, false)?))
    }}
    pub fn parse_literal(text: str) -> Result[Self, ParseError] {{
        Result.Ok(Self.from_le_bytes(integer_digits[{count}](text, 10, {flag}, true)?))
    }}''']
    if not wide:
        lines.append('''
    pub fn div_rem(self, divisor: Self) -> (Self, Self) {
        let q = self / divisor
        (q, self - q * divisor)
    }''')
    if not signed:
        if wide:
            lines.append('''
    pub fn carrying_add(self, rhs: Self, carry: bool = false) -> (Self, bool) {
        let (words, flag) = combine(self.words, rhs.words, false, carry)
        (Self { words }, flag)
    }
    pub fn borrowing_sub(self, rhs: Self, borrow: bool = false) -> (Self, bool) {
        let (words, flag) = combine(self.words, rhs.words, true, borrow)
        (Self { words }, flag)
    }''')
        else:
            lines.append('''
    pub fn carrying_add(self, rhs: Self, carry: bool = false) -> (Self, bool) {
        let pair = self + rhs
        let low = if carry { pair + 1 } else { pair }
        (low, pair < self or low < pair)
    }
    pub fn borrowing_sub(self, rhs: Self, borrow: bool = false) -> (Self, bool) {
        let pair = self - rhs
        let low = if borrow { pair - 1 } else { pair }
        (low, self < rhs or low > pair)
    }''')
    for op, symbol in [('add', '+'), ('sub', '-'), ('mul', '*')]:
        dest = difference if op == 'sub' else twice
        lines.append(f'''
    pub fn wide_{op}(self, rhs: Self) -> {dest} {{
        (self as {dest}) {symbol} (rhs as {dest})
    }}''')
        if not wide:
            lines.append(f'    pub fn wrapping_{op}(self, rhs: Self) -> Self {{ self {symbol} rhs }}')
        if signed:
            clip = 'if self < 0 { Self.MIN } else { Self.MAX }'
            if op == 'mul':
                clip = 'if (self < 0) != (rhs < 0) { Self.MIN } else { Self.MAX }'
            bad = {'add': '((self ^ answer) & (rhs ^ answer)) < 0',
                   'sub': '((self ^ rhs) & (self ^ answer)) < 0',
                   'mul': 'rhs != 0 and ((rhs == -1 and answer == Self.MIN) or answer / rhs != self)'}[op]
        else:
            clip = 'Self.MIN' if op == 'sub' else 'Self.MAX'
            bad = {'add': 'answer < self', 'sub': 'self < rhs',
                   'mul': 'rhs != 0 and answer / rhs != self'}[op]
        lines.append(f'''    pub fn checked_{op}(self, rhs: Self) -> Result[Self, ArithmeticError] {{
        let answer = self {symbol} rhs
        if {bad} {{ return Result.Err(ArithmeticError.Overflow) }}
        Result.Ok(answer)
    }}
    pub fn saturating_{op}(self, rhs: Self) -> Self {{
        self.checked_{op}(rhs) catch _ {{ {clip} }}
    }}''')
    for op, symbol in [('div','/'), ('rem','%')]:
        lines.append(f'''
    pub fn checked_{op}(self, rhs: Self) -> Result[Self, ArithmeticError] {{
        if rhs == 0 {{ return Result.Err(ArithmeticError.ZeroDivisor) }}''')
        if signed:
            lines.append('        if self == Self.MIN and rhs == -1 { return Result.Err(ArithmeticError.Overflow) }')
        lines.append(f'        Result.Ok(self {symbol} rhs)\n    }}')
    if wide:
        lines.append('''
    pub fn bit(self: &Self, index: usize) -> bool {
        (self.words[index / 64] & (1u64 << (index % 64))) != 0
    }
    pub fn set_bit(self: &mut Self, index: usize, on: bool) -> void {
        let flag = 1u64 << (index % 64)
        if on { self.words[index / 64] |= flag } else { self.words[index / 64] &= ~flag }
    }
    pub fn count_ones(self: &Self) -> usize {
        var count = 0usize
        for word in self.words { count += word.count_ones() }
        count
    }''')
    else:
        lines.append(f'''
    pub fn bit(self, index: usize) -> bool {{ (self & (1{name} << index)) != 0 }}
    pub fn set_bit(self: &mut Self, index: usize, on: bool) -> void {{
        let flag = 1{name} << index
        if on {{ self |= flag }} else {{ self &= ~flag }}
    }}
    pub fn count_ones(self) -> usize {{
        var n = self as {unsigned}
        var count = 0usize
        while n != 0 {{ count += 1; n &= n - 1 }}
        count
    }}''')
    lines.append(f'''
    pub fn get_bit(self, i: usize) -> Option[bool] {{
        if i >= {bits} {{ return Option.None }}
        Option.Some(self.bit(i))
    }}
    pub fn with_bit(self, i: usize, on: bool) -> Self {{
        var out = self
        out.set_bit(i, on)
        out
    }}
    pub fn count_zeros(self) -> usize {{ {bits} - self.count_ones() }}
    pub fn leading_zeros(self) -> usize {{
        var i = 0usize
        while i < {bits} and not self.bit({bits} - 1 - i) {{ i += 1 }}
        i
    }}
    pub fn trailing_zeros(self) -> usize {{
        var i = 0usize
        while i < {bits} and not self.bit(i) {{ i += 1 }}
        i
    }}
    pub fn rotate_left(self, count: usize) -> Self {{
        let k = count % {bits}
        if k == 0 {{ return self }}
        let x = self as {unsigned}
        ((x << k) | (x >> ({bits} - k))) as {typ}
    }}
    pub fn rotate_right(self, count: usize) -> Self {{
        self.rotate_left({bits} - count % {bits})
    }}
    pub fn is_power_of_two(self) -> bool {{
        self > 0 and (self & (self - 1)) == 0
    }}''')
    if not signed:
        one = 'Self.from_unsigned(1)' if wide else '1' + name
        lines.append(f'''
    fn ceiling_shift(self) -> usize {{
        if self <= 1 {{ return 0 }}
        {bits} - (self - 1).leading_zeros()
    }}
    pub fn next_power_of_two(self) -> Self {{ {one} << self.ceiling_shift() }}
    pub fn checked_next_power_of_two(self) -> Result[Self, ArithmeticError] {{
        let k = self.ceiling_shift()
        if k == {bits} {{ return Result.Err(ArithmeticError.Overflow) }}
        Result.Ok({one} << k)
    }}''')
    lines.append(f'''
    pub fn reverse_bits(self) -> Self {{
        var out: Self = 0
        for i in 0..{bits} {{ out.set_bit({bits} - 1 - i, self.bit(i)) }}
        out
    }}
    pub fn swap_bytes(self) -> Self {{ Self.from_be_bytes(self.to_le_bytes()) }}''')
    for order, j in [('le', 'i'), ('be', count + ' - 1 - i')]:
        read = '(self.words[i / 8] >> (i % 8 * 8)) as u8' if wide else '(self >> (i * 8)) as u8'
        store = (f'out.words[i / 8] |= (bytes[{j}] as u64) << (i % 8 * 8)' if wide
                 else f'out |= (bytes[{j}] as {name}) << (i * 8)')
        lines.append(f'''
    pub fn to_{order}_bytes(self) -> [{count}]u8 {{
        var bytes: [{count}]u8 = 0
        for i in 0..{count} {{ bytes[{j}] = {read} }}
        bytes
    }}
    pub fn from_{order}_bytes(bytes: [{count}]u8) -> Self {{
        var out: Self = 0
        for i in 0..{count} {{ {store} }}
        out
    }}
    pub fn write_{order}(self, dst: &mut [?]u8) -> Result[void, FieldError] {{
        if dst.len() < {count} {{ return Result.Err(FieldError.TooShort) }}
        let bytes = self.to_{order}_bytes()
        for i in 0..{count} {{ dst[i] = bytes[i] }}
        Result.Ok(())
    }}
    pub fn read_{order}(src: &[?]u8) -> Result[Self, FieldError] {{
        if src.len() < {count} {{ return Result.Err(FieldError.TooShort) }}
        var bytes: [{count}]u8 = 0
        for i in 0..{count} {{ bytes[i] = src[i] }}
        Result.Ok(Self.from_{order}_bytes(bytes))
    }}''')
    return '\n'.join(lines) + '\n}\n'


scalar = CORE / 'integer_ops.ava'
small = scalar.read_text().split(MARKER)[0].rstrip() + '\n\n' + MARKER
for signed in (False, True):
    for suffix in ['8', '16', '32', '64', 'size']:
        small += methods(('i' if signed else 'u') + suffix, 64 if suffix == 'size' else int(suffix), signed)
end = "// End of generated methods."
_, marker, tail = scalar.read_text().partition(end)
if not marker:
    raise ValueError(f"missing end marker for generated methods in {scalar}")
scalar.write_text(small.rstrip() + "\n\n" + marker + tail)
wide = CORE / 'wide.ava'
src = wide.read_text().split(MARKER)[0].rstrip() + '\n\n'
if IMPORT not in src:
    src = IMPORT + src
_, marker, tail = wide.read_text().partition(end)
if not marker:
    raise ValueError(f"missing end marker for generated methods in {wide}")
wide.write_text((src + MARKER + methods('UInt', None, False) + methods('Int', None, True)).rstrip() + "\n\n" + marker + tail)
