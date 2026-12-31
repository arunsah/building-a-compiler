# Optional tools

You can skip this directory when [building the compiler or running a program](../README.md#run-a-program). The generated files are already in the repository.

Run the commands below from the repository root. The lesson examples assume you have built `./ava`.

## Lesson 46 · Verify a function

To inspect the proof input, run `./ava show proof examples/verification/division.ava`. This works without Python.

To check the function with Z3, follow the [solver setup](../examples/verification/README.md), then run

```sh
./ava verify examples/verification/division.ava divide
```

The compiler looks for [tools/verify.py](verify.py) relative to the `ava` executable and runs it with `python3` from your PATH. The result applies to the selected function and can be a proof, a counterexample or `unknown`.

## Lesson 54 · Reuse a build

[reuse.py](reuse.py) saves one build result and the inputs that produced it. With Python 3.9 or later, run the following block once, then repeat **only the last command**.

```sh
t=$(mktemp -d)
python3 -B tools/reuse.py "$t/record" "$t/program" build examples/modules/diamond/main.ava --no-prelude
```

Expect a `miss` followed by a `hit`. The script can overwrite both files. Use a separate pair for each build. See the [build reuse examples](../examples/incremental/README.md) for other actions and limitations.

## Lesson 57 · Save an offline package snapshot

To run the chart directly from the local mirror, use the compiler alone.

```sh
./ava eval examples/packages/chart.ava --packages examples/packages/mirror
```

To save the exact files the chart uses and check them against a receipt, use [packages.py](packages.py) with Python 3.9 or later. It imports helpers from [reuse.py](reuse.py).

```sh
t=$(mktemp -d)
cp examples/packages/chart.ava "$t/chart.ava"
python3 -B tools/packages.py fetch "$t/chart.ava" examples/packages/mirror "$t/edition"
python3 -B tools/packages.py verify "$t/edition"
python3 -B tools/packages.py offline "$t/edition" eval "$t/chart.ava"
```

Both runs print `42`. Here `fetch` copies from a local directory and makes no network requests. Use a new directory for each [snapshot](../examples/packages/README.md).

## Regenerate source files

Run a generator only when changing its template or reproducing the generated code. These commands write directly to the files listed below. Start with a clean working tree and review the changes with `git diff`.

| Lesson | Command | What it writes |
| --- | --- | --- |
| 39, 44 | `python3 -B tools/generate_unicode.py` | Identifier, normalisation and operator tables in `unicode_data.h` |
| 40 | `python3 -B tools/generate_text_tables.py` | Identifier and normalisation tables in `lib/std/unicode/tables.ava` |
| 41 | `python3 -B tools/generate_integers.py` | Integer methods in `lib/core/integer_ops.ava` and `lib/core/wide.ava` |
| 41 | `python3 -B tools/generate_codecs.py` | Integer encoders and decoders in `lib/std/encoding/encode.ava` and `lib/std/encoding/decode.ava` |
| 42 | `python3 -B tools/generate_floats.py` | Floating-point methods in `lib/core/floats.ava` and formatting in `lib/std/fmt/format.ava` |

Both Unicode generators require Python's Unicode **16.0.0** database. Check it with `python3 -c 'import unicodedata; print(unicodedata.unidata_version)'`. If the version differs, keep the checked-in tables. The other generators use only the Python standard library.

## Read an interpreter profile

[avaprof](avaprof/README.md) is written in Ava. Use it to check the file produced by `ava run` with `--profile`, count branch outcomes and compare runs.

## Lesson 68 · Verify and extract Ava examples

[avadoc](avadoc/README.md) reads the example directives in the companion README. Run `./ava run tools/avadoc/main.ava -- check README.md` to check the page structure. Change `check` to `test` to run trusted examples. The `guide` and `extract` commands create new copies without running the programs. The tool itself is written in Ava.
