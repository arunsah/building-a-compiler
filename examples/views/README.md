# Slices and views · Lesson 34

A parameter of type `&mut [?]u8` can borrow a whole writable array with `fill(buffer)` or a selection with `fill(buffer[..n])`. The explicit `fill(&mut buffer)` works too. A local view still starts with `&` or `&mut`.

## Part A · Read an occupied prefix

A scanner has four slots. Three contain the tokens for `4+2`. The fourth still holds a digit from an earlier scan. Run these commands from the checkout after rebuilding the compiler.

```sh
./ava eval examples/views/scanner.ava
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

### What remains after the last token?

```sh
./ava eval examples/views/native/remaining.ava
./ava eval examples/views/native/prefix-check.ava
```

Both programs print 42. In [remaining.ava](native/remaining.ava), the scanner joins the digits in `4+2`. At cursor 3, `&occupied[cursor..]` has length zero. Replace it with `&tokens[cursor..]` and the first check returns −1 because the spare 9 is visible.

In [prefix-check.ava](native/prefix-check.ava), a request for four elements succeeds on the full array. Try the same request on its first three elements. The helper checks the view length before slicing, so `?` propagates the error and `catch` supplies 2. The result is `10 * 4 + 2`.

### Which length does the check use?

In [logical-bound.ava](errors/logical-bound.ava), the view starts at index 2 and has length 3. Reading its index 3 would reach a real element of the original array. Run the example to see why that read still fails.

```sh
./ava eval examples/views/errors/logical-bound.ava
./ava eval examples/views/errors/inclusive.ava
./ava eval examples/views/errors/empty.ava
```

An [inclusive endpoint at the length](errors/inclusive.ava) fails during selection. An [empty suffix](errors/empty.ava) succeeds until the reader attempts to read its last element. Check the length before subtracting one.

### How long does the borrow last?

The [conflict example](errors/conflict.ava) keeps a child view alive across a write. Save the value of `child[0]` before the assignment and return the saved integer. The checker can now release both borrows before the write.

Try checking the other rejected examples. [A local selection](errors/bare.ava) needs an explicit `&`. [An array literal](errors/temporary.ava) needs a local owner. [A shared view](errors/write.ava) permits reads only.

## Part B · Write six pixels

[Pixels](pixels.ava) reads alternate columns from the bottom row upwards and writes the last two columns of the same frame. The input and output share rows. Their column selections prove they can be used together.

```sh
./ava eval examples/views/pixels.ava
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

### Check dimensions before writing

In [image.ava](image.ava), both parameters of `brighten` use `[rows?, cols?]`. Repeating a name requires equal lengths on the corresponding axes. The two views can still have different strides. Run the example and inspect the branch before the call.

```sh
./ava eval examples/views/image.ava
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

Use `./ava check` on [unequal fixed lengths](errors/unequal.ava), [unproved equality](errors/unproved.ava), [an erased constraint](errors/erased.ava) and [an indirect checked invocation](errors/indirect.ava). A known mismatch fails even with `.checked()`. Run `./ava eval examples/views/errors/height.ava` to see why selecting four rows from a three-row frame fails before the shape check.

## Part C · Follow the address across a call

Run these commands from the checkout. The compiler emits Linux x86-64 code on both hosts.

```sh
./ava show asm examples/views/native/wide.ava
./ava eval examples/views/image.ava
out=$(mktemp -d)
./ava build examples/views/image.ava "$out/image"
```

On Linux x86-64, capture the expected nonzero exit status even if your shell stops on errors.

```sh
chmod +x "$out/image"
result=0
"$out/image" || result=$?
echo "$result"
```

Expect 42. The input starts at byte 48 of the frame. Its row stride is −24 bytes and its column stride is 8 bytes. The output starts at byte 16 and advances by 24 and 4 bytes. Try reversing the wrong axis. The total alone can miss the error, so the program checks the output in order.

Each program below returns 42. Try `./ava eval` first, then inspect the assembly.

| Program | What to look for |
|---|---|
| [child.ava](native/child.ava) | The child starts at 4. Its parent still starts at 2 after the indirect call. |
| [context.ava](native/context.ava) | The contextual parameter forwards the same descriptor through two functions. |
| [dynamic.ava](native/dynamic.ava) | One body selects the bottom left or top right corner according to a runtime axis. |
| [empty.ava](native/empty.ava) | A row can exist with zero columns. A unit element can exist with zero bytes. |
| [suffix.ava](native/suffix.ava) | A generic lookup gathers a strided row into an independent fixed array. |
| [scatter.ava](native/scatter.ava) | Replace a reversed, stepped row through a generic mutable view. Check both skipped columns and the old row. |
| [wide.ava](native/wide.ava) | The sixth argument uses `r9`, the seventh uses the stack and `r10` points to independent result storage. |

[Compile the image client separately](libraries/README.md) to see which changes require a new client.
