# Slices and views · Lesson 34

A parameter of type `&mut [?]u8` can borrow a whole writable array with `fill(buffer)` or a selection with `fill(buffer[..n])`. The explicit `fill(&mut buffer)` works too. A local view still starts with `&` or `&mut`.

## Part A · Read an occupied prefix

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

## Part B · Write six pixels

[Pixels](pixels.ava) reads alternate columns from the bottom row upwards and writes the last two columns of the same frame. The input and output share rows. Their column selections prove they can be used together.

```sh
./ava run examples/views/pixels.ava
./ava show ir examples/views/axes.ava
./ava test examples/views
```

The result is 42. Change `4..` to `2..4` in the output selection inside `render`. The width stays two but the writer now competes with the reader for column two. The checker rejects the second borrow.

| Program | Result | Experiment |
|---|---:|---|
| [axes.ava](axes.ava) | 36 | Read a 3 × 2 view with byte strides −16 and 8. Check the difference between an empty row and a missing one. |
| [walks.ava](walks.ava) | 531642 | Swap the order of stepping and reversal. Compare the first selected positions. |
| [regions.ava](regions.ava) | 42 | Borrow separate columns and alternate elements. Write through a parent between two live child regions. |
| [forward.ava](forward.ava) | 42 | Remove the early return to expose a write before the next iteration reads the input. |
| [bands.ava](bands.ava) | 42 | Validate runtime ranges before either mutable borrow. Distinguish invalid bounds, overlap and an empty band. |
| [tile.ava](tile.ava) | 23569356 | Copy the top-right square before and after a write. Lend two complete rows directly. |

### What does a check establish?

Use `data.check_disjoint(a, b, axis = 1)?` to propagate a bounds or overlap failure. Use `data.disjoint(a, b, axis = 1)` when a Boolean suffices. Keep the selectors in immutable bindings and use the same logical axis of the same receiver. The successful path establishes separation. A shared parent still permits reads only.

Run `./ava check` on [overlapping walks](errors/overlap.ava), [a continuing failure handler](errors/recover.ava), [a column passed as a contiguous array](errors/layout.ava) and [a copy without known dimensions](errors/unknown-copy.ava) to see the diagnostics. Run `./ava run examples/views/errors/zero-step.ava` to see why even an empty selection requires a positive step.

## Part B · Check dimensions before writing

In [image.ava](image.ava), both parameters of `brighten` use `[rows?, cols?]`. Repeating a name requires equal lengths on the corresponding axes. The two views can still have different strides. Run the example and inspect the branch before the call.

```sh
./ava run examples/views/image.ava
./ava show ir examples/views/image.ava
./ava test examples/views
```

The first call to `render` gives the output two rows. The input has three. After evaluating both arguments, `brighten.checked(input, output)` reports a shape error and skips the body. Parameter 1, axis 0 identifies the output height. Both indices start at zero. The entire frame stays unchanged.

The second call supplies three rows and returns 42. Remove `.reversed(axis = 0)` and run again. The sum is still 42, but the first row now contains 2 and 4 where we expected 10 and 12. The ordered comparison returns −3.

| Program | Result | Experiment |
|---|---:|---|
| [batches.ava](batches.ava) | 1266 | Vary two runtime dimensions while retaining a fixed extent and element type. Count the specialisations in the IR. |
| [constraints.ava](constraints.ava) | 42 | Follow the same dimensions through a contextual argument and rename them in a function type. |
| [checked.ava](checked.ava) | 42 | Count argument evaluations and body entries. Distinguish a rejected call from a domain error returned by the body. |
| [product.ava](product.ava) | 154 | Multiply two matrices and try a zero inner dimension. Check all four output cells. |

Use `./ava check` on [unequal fixed lengths](errors/unequal.ava), [unproved equality](errors/unproved.ava), [an erased constraint](errors/erased.ava) and [an indirect checked invocation](errors/indirect.ava). A known mismatch fails even with `.checked()`. Run `./ava run examples/views/errors/height.ava` to see why selecting four rows from a three-row frame fails before the shape check.

At this checkpoint, view operations execute in the interpreter and during compile-time evaluation. Native emission and published interfaces for views come later. Fixed arrays and ordinary ranges still support native code.
