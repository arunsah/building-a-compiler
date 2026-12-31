# Owning UTF-8

Build as in [Text in Ava](../text/README.md) and run `sh examples/strings/check.sh`.
Try `./ava eval examples/strings/growth.ava` first. A return of 42 checks an
unsuccessful replacement and a successful one. [Clone](clone.ava) exercises a
separate owner. [Borrow](borrow.ava) follows a view through a named argument,
a function value, a generic and a contextual parameter. [Collection](collection.ava)
contrasts owned text with literal-backed keys.

[UTF-8](utf8.ava) includes embedded NUL, an incomplete final scalar and invalid
continuations. Run `./ava test examples/strings/utf8.ava` for the rejection cases.
[Boundary](boundary.ava) hands a counted span to [C](counted.c). Use the script
to compile and link the two objects.

On Linux x86-64, capture [snapshot](snapshot.ava) and [report](report.ava) with
stdout and stderr separated. The harness checks four lines against three
render effects, then checks the report with both repeated and distinct digits.
The scanner itself is [a pure function](../text/report.ava).
