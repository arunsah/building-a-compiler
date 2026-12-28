# Computing an array length

From the repository root run `sh examples/dimensions/check.sh`.
Use `AVA=/path/to/ava` to select another compiler.

* `named.ava` counts seven-bit groups in two words and uses the result as a length.
* `direct.ava` puts the same call inside the brackets. Compare `ava show ir` on the two programs.
* `imported.ava` gets the sizing policy from `sizes.ava`.
* `forward.ava` forwards a compile-time argument through a second function. The helper assumes a representable next power of two.
* `width.ava` can read a file descriptor at runtime. Change the argument of `choose` to zero to see which operation prevents compile-time evaluation.
* `coordinate.ava` uses a runtime argument. A call between brackets can also be a subscript.
* `labels.ava` compares a named argument with a positional one. Only the second N in `cap(N = N)` is a value to substitute.
* `sizes_checked.ava` keeps ordinary wrapping inside a helper and checks the arithmetic combining its result with other lengths. The script also rejects overflowing direct and named dimensions.
