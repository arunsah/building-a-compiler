# Integer families

Run `sh examples/integers/check.sh` from the companion root. The default compiler is `./ava`.
Use `python3 examples/integers/vectors.py` for a second check with independent exact results.
Both scripts also run emitted executables on Linux x86-64.

* `widths.ava` compares the suffix, family spelling and scalar width inference.
* `arithmetic.ava` moves a carry into a second word and checks signed division.
* `boundary.ava` checks the largest supported width, the signed minimum, conversions and a shared generic body.
* `provider.ava` and `client.ava` exchange two and three words across an object boundary. The script builds the generated interface in a temporary directory.

* `policies.ava` separates a wrapped answer from a wider answer, clipping and an explicit failure.
* `mask.ava` packs 256 flags in 32 bytes and rotates three words.
* `conversions.ava` compares explicit, lossless, checked and clipping conversions.
* `fields.ava` checks the entire emitted byte sequence before attempting a round trip.
* `text.ava` compares individual fragments with their expected text, including padding and groups.

The width-specific method declarations in core are checked in. Run `python3 tools/generate_integers.py` after changing the shared policies. Edit the handwritten word algorithms above the marker in `wide.ava`.
