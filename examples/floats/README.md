# Five floating formats

From the repository root run `sh examples/floats/check.sh` and
`python3 examples/floats/vectors.py`. Set AVA to select a different
compiler. Both drivers also execute their outputs on Linux x86-64.

* Start with literals and inference. Move a precision annotation from the
  original literal to a conversion after storing it. Compare to_bits().
* Compare signed zero and NaN with comparison.ava. Try both tie
  directions and separate rounding in rounding.ava.
* In arithmetic and constant, compare runtime and compile-time results
  with independent bit patterns. In conversions, compare truncation,
  clipping and checked refusal at both scalar and multiword widths.
* Generate the provider interface before building the client. Its defaults
  include a negative zero and a NaN with a specific low byte.
* The text and roundtrip examples check short decimal output through
  the standard formatter. Try the row and the column in kernel.ava.

Each number is a fixed-width core value with a private representation.
All arithmetic uses Ava software methods. The compiler converts decimal
tokens directly to the selected precision. No host floating library is needed.
The source of the shared implementation is above the generated section in
`lib/core/floats.ava`. Refresh the entry points with
`python3 tools/generate_floats.py` after changing their templates.
