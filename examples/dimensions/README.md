# Computing an array length

From the repository root run `sh examples/dimensions/check.sh`.
Use `AVA=/path/to/ava` to select another compiler.

* `named.ava` counts seven-bit groups in two words and uses the result as a length.
* `direct.ava` puts the same call inside the brackets. Compare `ava show ir` on the two programs.
* `imported.ava` gets the sizing policy from `sizes.ava`.
* `forward.ava` forwards a compile-time argument through a second function. The helper assumes a representable next power of two.
* `width.ava` can read a file descriptor at runtime. Change the argument of `choose` to zero to see which operation prevents compile-time evaluation.
* `coordinate.ava` uses a runtime argument. A call between brackets can also be a subscript.
