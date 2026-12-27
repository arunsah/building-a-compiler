"""Rebuild the five format-specific entry points from the repo root."""
from pathlib import Path

path = Path("lib/core/floats.ava")
formats = [('f16', 10, 5), ('bf16', 7, 8), ('f32', 23, 8), ('f64', 52, 11), ('f128', 112, 15)]
text = path.read_text().split('// Generated below')[0].rstrip() + '\n\n// Generated below by tools/generate_floats.py.\n'
for name, frac, exp in formats:
    width = 1 + frac + exp
    u = f'u{width}'
    mask = ((1 << exp) - 1) << frac
    sign = 1 << (width - 1)
    text += f'''
pub struct {name} {{ storage: [1]{u} }}

impl {name} {{
    pub const BITS: usize = {width}
    pub const INFINITY: Self = Self.from_bits({mask:#x})
    pub const NAN: Self = Self.from_bits({mask | (1 << (frac-1)):#x})
    pub const MAX: Self = Self.from_bits({mask-1:#x})
    pub const MIN_POSITIVE: Self = Self.from_bits({1<<frac:#x})
    pub fn from_bits(bits: {u}) -> Self {{ Self {{ storage = [bits] }} }}
    pub fn to_bits(self) -> {u} {{ self.storage[0] }}
    pub fn is_nan(self) -> bool {{ (self.to_bits() & {sign-1:#x}) > {mask:#x} }}
    pub fn is_finite(self) -> bool {{ (self.to_bits() & {sign-1:#x}) < {mask:#x} }}
    pub fn is_infinite(self) -> bool {{ (self.to_bits() & {sign-1:#x}) == {mask:#x} }}
    pub fn is_sign_negative(self) -> bool {{ self.to_bits() >= {sign:#x} }}
    pub fn abs(self) -> Self {{ Self.from_bits(self.to_bits() & {sign-1:#x}) }}
    fn negate(self) -> Self {{ Self.from_bits(self.to_bits() ^ {sign:#x}) }}
    fn less(self, other: Self) -> bool {{
        if self.is_nan() or other.is_nan() or self == other {{ return false }}
        if self.is_sign_negative() != other.is_sign_negative() {{ return self.is_sign_negative() }}
        if self.is_sign_negative() {{ return self.to_bits() > other.to_bits() }}
        self.to_bits() < other.to_bits()
    }}
    fn less_equal(self, other: Self) -> bool {{ self.less(other) or self == other }}
    fn greater(self, other: Self) -> bool {{ other.less(self) }}
    fn greater_equal(self, other: Self) -> bool {{ other.less_equal(self) }}
'''
    text += f'''}}

impl Equal for {name} {{
    fn equal(self, other: Self) -> bool {{
        if self.is_nan() or other.is_nan() {{ return false }}
        self.to_bits() == other.to_bits() or (self.abs().to_bits() == 0 and other.abs().to_bits() == 0)
    }}
}}
'''
path.write_text(text)
