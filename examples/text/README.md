# Text in Ava

Build from the companion root. Keep the generated `unicode_data.h` next to
`ava.c`. The build uses C17 and the checked-in tables.

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava run examples/text/bytes.ava
./ava run examples/text/names.ava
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
