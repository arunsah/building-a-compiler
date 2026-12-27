"""Generate length-prefixed native test cases, keeping expected values independent."""
from itertools import product
from pathlib import Path
import subprocess
import sys

corpus = Path(sys.argv[1]).read_text(encoding="utf-8")
assert corpus.startswith('# NormalizationTest-16.0.0.txt')
pairs = []
for line in corpus.splitlines():
    if not line or line[0] in '@#':
        continue
    row = [''.join(chr(int(ch, 16)) for ch in column.split())
           for column in line.split(';')[:5]]
    pairs.extend((x, row[1] if i < 3 else row[3]) for i, x in enumerate(row))
assert len(pairs) == 99825

if len(sys.argv) > 3:
    assert all('\n' not in x and '\n' not in y for x, y in pairs)
    output = subprocess.run([sys.argv[3]], check=True, stdout=subprocess.PIPE,
                            input=''.join(x+'\n' for x,y in pairs).encode()).stdout
    assert output == ''.join(y+'\n' for x,y in pairs).encode()
    print('C NFC comparisons', len(pairs))


def words(limit):
    for n in range(limit + 1):
        for s in product('aé😀', repeat=n):
            yield ''.join(s)


with open(sys.argv[2], 'wb') as stream:
    def record(*fields):
        data = b'\xff'.join(s.encode() for s in fields)
        assert 0 < len(data) < 2048 or len(fields) == 2
        stream.write(len(data).to_bytes(2, 'little') + data)

    for x, y in pairs:
        record(x, y)
    for s in words(5):
        for p in words(3):
            for r in ['', 'a', 'é', 'aa']:
                record(s, p, r, s.replace(p, r))
    stream.write(bytes(2))
print('Generated', len(pairs), 'NFC cases and 58240 replacement cases')
