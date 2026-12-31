# Text in Ava

Build from the companion root. Keep the generated `unicode_data.h` next to
`ava.c`. The build uses C17 and the checked-in tables.

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava eval examples/text/bytes.ava
./ava eval examples/text/names.ava
./ava show tokens examples/text/names.ava
./ava show ast examples/text/delimiters.inc
sh examples/text/check.sh
```

The byte example returns 169, the second byte of é. The identifier example
returns 42. The second spelling of café uses e and U+0301. The Hindi
function name contains U+095C in the declaration and U+0921 U+093C at
the call. Both pairs share NFC keys. The token listing keeps each spelling
as written. The test script generates additional inputs from byte escapes so
the comparison still runs if an editor normalises the file.

The delimiter example is a parser exercise. Its call to `render` and its
`Point` are deliberately unresolved. Find the two template nodes, the
structure and the addition in the printed tree. A backtick fence at the
start of a line keeps the earlier excerpt out of that tree.

The tables pin source identity to Unicode 16.0.0. To reproduce them use
`python3 tools/generate_unicode.py` with that version of Python’s Unicode
database. Run the script only when working on the tables.

## Inspect text storage

Run each example with the compiler from the same checkout.

```sh
./ava test examples/text/characters.ava
./ava show ir examples/text/characters.ava
./ava show ir examples/text/literals.ava
./ava show asm examples/text/literals.ava
./ava test examples/text/scalars.ava
./ava eval examples/text/report.ava
./ava test examples/text/report.ava
```

The four programs each return 42. In the literal program, look for the length
seven and a constant pointing into the text pool. The target puts a copy in
read-only storage. NUL is legal inside the span. In the scalar program, byte
2 is 169 while scalar 1 is U+00E9. Moving an empty byte slice from 1 to 2
puts its endpoints inside a scalar. The scanner uses two shared byte views
and checks all eight split positions, including the two empty chunks.
