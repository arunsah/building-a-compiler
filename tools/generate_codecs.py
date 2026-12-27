"""Register each integer family with the three formats. Rebuild from the repo root."""
from pathlib import Path

root = Path('lib/std/encoding')
enc, dec = [], []
for family in ['u', 'i']:
    signed = str(family == 'i').lower()
    for width in ['8', '16', '32', '64', 'size', 'Bits']:
        typ, prefix, n = family + width, 'impl', '8' if width == 'size' else ''
        if width == 'Bits':
            typ = ('UInt' if family == 'u' else 'Int') + '[Bits]'
            prefix, n = 'impl[const Bits: usize]', 'Bits / 8'
        elif width != 'size':
            n = str(int(width) // 8)
        for fmt, order in [('Compact', ''), ('LittleEndian', 'le'), ('BigEndian', 'be')]:
            if order:
                length = n
                write = f'''self.write_{order}(dst) catch _ {{ return Result.Err(WriteError.TooShort) }}
        Result.Ok({n})'''
                read = f'''let x = Self.read_{order}(src) catch _ {{ return Result.Err(DecodeError.Truncated) }}
        Result.Ok((x, {n}))'''
            else:
                length = f'leb.length(self, {signed})'
                write = f'leb.write(self, dst, {signed})'
                read = f'''let (bytes, n) = leb.read[{n}](src, {signed})?
        Result.Ok((Self.from_le_bytes(bytes), n))'''
            enc.append(f'''
{prefix} Encode[{fmt}] for {typ} {{
    fn encoded_len(self: &Self) -> usize {{ {length} }}
    fn write_to(self: &Self, dst: &mut [?]u8) -> Result[usize, WriteError] {{
        {write}
    }}
}}
''')
            dec.append(f'''
{prefix} Decode[{fmt}] for {typ} {{
    fn read_from(src: &[?]u8) -> Result[(Self, usize), DecodeError] {{
        {read}
    }}
}}
''')

for action, code in [('encode', enc), ('decode', dec)]:
    path = root / (action + '.ava')
    path.write_text(path.read_text().split('// Generated below')[0].rstrip()
                    + '\n\n// Generated below by tools/generate_codecs.py.\n' + ''.join(code))
