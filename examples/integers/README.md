# Integer families

Run `sh examples/integers/check.sh` from the companion root. The default compiler is `./ava`.
Use `python3 examples/integers/vectors.py` for a second check with independent exact results.
Both scripts also run emitted executables on Linux x86-64.

* `widths.ava` compares the suffix, family spelling and scalar width inference.
* `arithmetic.ava` moves a carry into a second word and checks signed division.
* `boundary.ava` checks the largest supported width, the signed minimum, conversions and a shared generic body.
* `provider.ava` and `client.ava` exchange two and three words across an object boundary. The script builds the generated interface in a temporary directory.
