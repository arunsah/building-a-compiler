# UTF-8 queries and transformation

Start at the repository root with the compiler built as in [Text in Ava](../text/README.md).
Run `sh examples/processing/check.sh`. Each small program below returns 42.

| Program | What changes? |
| --- | --- |
| [query](query.ava) | One buffer queries three different keys. A retained value borrows the map. |
| [collisions](collisions.ava) | Every key has the same complete hash. |
| [fields](fields.ava) | One source loan covers four spans. A refused normalisation retires the scratch allocation. |
| [patterns](patterns.ava) | A character, a pair and a predicate all report byte offsets. |
| [split](split.ava) | Zero-width matches, adjacent separators and fallible replacement. |
| [nfc](nfc.ava) | Composition, exclusion, blocking and algorithmic Hangul. |

[visits](visits.ava) prints three dots on stderr on Linux. The zero-limit call never
invokes its predicate and the second call invokes it once per scalar.

## Full comparison on Linux x86-64

Supply the original [Unicode 16 NormalizationTest.txt](https://www.unicode.org/Public/16.0.0/ucd/NormalizationTest.txt)
as the first input. Python generates records from its five columns plus a
separate replacement sweep. Each record has a two-byte little-endian byte
count. FF separates valid UTF-8 fields and a zero length ends the stream.

```sh
work=$(mktemp -d)
python3 examples/processing/cases.py /path/to/NormalizationTest.txt "$work/cases"
CASES="$work/cases" sh examples/processing/check.sh
```

[corpus](corpus.ava) reports 158065 comparisons. The checked-in table generator
requires a Python Unicode database at 16.0.0. Reading the test file and building
the compiler do not require regeneration.
