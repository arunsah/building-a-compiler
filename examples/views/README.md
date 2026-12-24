# Shared views · Lesson 34, Part A

A scanner has four slots. Three contain the tokens for `4+2`. The fourth still holds a digit from an earlier scan. Run these commands from the checkout after rebuilding the compiler.

```sh
./ava run examples/views/scanner.ava
./ava show ir examples/views/frames.ava
./ava test examples/views
```

The scanner prints 6. In [scanner.ava](scanner.ava), change `scan(3)` in `main` to `scan(4)` to include the spare digit. The result becomes 15. Both lengths fit in the array. The caller chooses the occupied prefix, and the reader can only index within that prefix.

| Program | Result | Experiment |
|---|---:|---|
| [ranges.ava](ranges.ava) | 35 | Apply the same open-ended request to lengths 4 and 6 |
| [length.ava](length.ava) | 343 | Pass three arrays to one `length(xs: &[?]i32)` |
| [selection.ava](selection.ava) | 24 | Read two overlapping views, then write to the owner |
| [validation.ava](validation.ava) | 842856 | Count 84 half-open intervals, including 28 empty ones, and 56 inclusive intervals |
| [frames.ava](frames.ava) | 100 | Add the last elements of two views borrowed from the caller |

## Which length does the check use?

In [logical-bound.ava](errors/logical-bound.ava), the view starts at index 2 and has length 3. Reading its index 3 would reach a real element of the original array. Run the example to see why that read still fails.

```sh
./ava run examples/views/errors/logical-bound.ava
./ava run examples/views/errors/inclusive.ava
./ava run examples/views/errors/empty.ava
```

An [inclusive endpoint at the length](errors/inclusive.ava) fails during selection. An [empty suffix](errors/empty.ava) succeeds until the reader attempts to read its last element. Check the length before subtracting one.

## How long does the borrow last?

The [conflict example](errors/conflict.ava) keeps a child view alive across a write. Save the value of `child[0]` before the assignment and return the saved integer. The checker can now release both borrows before the write.

Try checking the other rejected examples. [A local selection](errors/bare.ava) needs an explicit `&`. [An array literal](errors/temporary.ava) needs a local owner. [A shared view](errors/write.ava) permits reads only.

This checkpoint supports shared rank-one views in the interpreter and during required evaluation. The compiler diagnoses attempts to emit native code that still uses views. Ordinary ranges and fixed arrays continue to support native code.
