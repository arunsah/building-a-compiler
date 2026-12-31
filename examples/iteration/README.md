# Iteration and `for` loops · Lesson 35

In the scanner, `total(s)` uses the declared `&mut Scanner` parameter. The loop still distinguishes value iteration from `for slot in &mut s.tokens[start..]`. The loop chooses its own item permission.

## Part A · Where does execution resume?

Build the compiler, then run these commands from the checkout.

```sh
cc -std=c17 -Wall -Wextra -pedantic -Werror ava.c -o ava
./ava test examples/iteration
./ava eval examples/iteration/labels.ava
./ava show ir examples/iteration/doubling.ava
./ava show ir examples/iteration/search.ava
```

| Section | Program | Result | What to inspect |
|---|---|---:|---|
| 1 | [counter.ava](counter.ava) | 134 | Four calls to `next()` obtain 1 through 4. Replace the break with a continue to count the final request for `None`. |
| 2 | [doubling.ava](doubling.ava) | 11 | Find the single `mul.i32` shared by both paths. |
| 2 | [fibonacci.ava](fibonacci.ava) | 1321 | The tuple update reads both old values before assigning either destination. |
| 3 | [search.ava](search.ava) | 1 | Two jumps carry different `Option[usize]` variants into one block. |
| 4 | [labels.ava](labels.ava) | 12342 | The final digit is the row index. Try continuing the inner loop instead, then try advancing past 8. |
| 4 | [control.ava](control.ava) | 42 | A labelled break carries both coordinates across two nested ranges. |
| 5 | [maximum.ava](maximum.ava) | 3507 | The final continue checks for completion before advancing. |
| 5 | [saved.ava](saved.ava) | 1524 | Both loops start afresh after a single evaluation of the upper endpoint. |
| 6 | [order.ava](order.ava) | 531642 | Compare stepping before reversal with reversal before stepping. |
| 6 | [limits.ava](limits.ava) | 42 | Compare 32640 at compile time and runtime, then check a step wider than the endpoint type. |
| 6 | [product.ava](product.ava) | 154 | Compare three nested ranges with the [earlier matrix product](../views/product.ava). |

Declare a loop label with `outer:`. Both `continue :outer` and `break :outer` name that loop. A plain `break value` supplies a result to the nearest loop, which must be a `loop` expression. In the last test in [control.ava](control.ava), replace `continue :outer` with `break` and watch where the extra 7 appears.

Use `ava eval` to inspect a full integer result. A Linux process exit status preserves only the low eight bits. The limits example checks the full sum inside Ava.

### Failures to try

The tests above leave the [errors](errors) folder out of discovery. Check individual files to separate a source error from a failure during execution.

```sh
./ava check examples/iteration/errors/mismatch.ava
./ava check examples/iteration/errors/boundary.ava
./ava check examples/iteration/errors/update-borrow.ava
./ava eval examples/iteration/errors/open.ava
./ava eval examples/iteration/errors/zero-step.ava
```

The first three reject incompatible break values, a label outside an anonymous function and a write while the update still needs a shared borrow. The last two pass checking. Execution discovers a missing endpoint in a returned range and an invalid step on an empty range.

## Part B · Which storage does the item name?

### Sections 7–10

Run the examples from the checkout. The two IR listings show where each subscript is evaluated and where its result is reused.

```sh
./ava test examples/iteration
./ava eval examples/iteration/coordinates.ava
./ava show ir examples/iteration/coordinate-once.ava
./ava show ir examples/iteration/coordinate-write.ava
```

| Section | Program | Result | What to inspect |
|---|---|---:|---|
| 7 | [occupied.ava](occupied.ava) | 6 | A shared traversal visits the occupied prefix. The spare digit stays out of the sum. |
| 7 | [reading.ava](reading.ava) | 142 | One call creates the temporary array. The tests also cover empty rows and a writable view lent for reading. |
| 7 | [first-column.ava](first-column.ava) | 36963 | Compare the first column of the reversed view before and after a write. The saved row keeps its old value. |
| 8 | [buffer.ava](buffer.ava) | 6 | Change the suffix in place. The tests inspect every slot, including those outside the sum. |
| 8 | [columns.ava](columns.ava) | 42 | Read one column while writing to the other. |
| 8 | [strided-items.ava](strided-items.ava) | 3175 | The digits give the visit order. Check which cells changed in the owner. |
| 8 | [row-transfers.ava](row-transfers.ava) | 127 | Follow a labelled continue and break. The test also returns early through `?`. |
| 9 | [axes.ava](axes.ava) | 42 | One consumer accepts all three runtime choices. Inspect the remaining lengths and strides. |
| 9 | [empty-planes.ava](empty-planes.ava) | 203 | Count two, zero and three planes. Each contains zero elements. |
| 9 | [axis-exercise.ava](axis-exercise.ava) | 36 | Select the middle axis after reversing the last one. |
| 10 | [coordinates.ava](coordinates.ava) | 79021346 | Compare element order with coordinate lookup on a reversed, stepped view. |
| 10 | [prefix.ava](prefix.ava) | 79 | Select a fixed row by value and borrow a strided row through the same prefix. |
| 10 | [coordinate-once.ava](coordinate-once.ava) | 12 | Both coordinate projections read the result of one call. |
| 10 | [coordinate-write.ava](coordinate-write.ava) | 73 | The load and store use the same checked indices even when the coordinate changes. |
| 10 | [coordinate-exercise.ava](coordinate-exercise.ava) | 272 | Follow a write through a two-axis prefix back to the owner. Try changing the prefix to `[1, 1]`. |

### Failures to try

```sh
./ava check examples/iteration/errors/shared-item.ava
./ava check examples/iteration/errors/overlap.ava
./ava check examples/iteration/errors/mixed.ava
./ava eval examples/iteration/errors/axis.ava
```

The checker rejects a write through a shared item, an overlapping owner access and a coordinate mixed with another selector. In the last example the runtime axis is outside the rank-three interval `-3..=2`. Validation must run even when the array has no scalar elements.

### Sections 11–12

`enumerate()` numbers visits from zero. An ordinal stays immutable when the item is writable. Apply the transformations in the desired order, then put `enumerate()` last. The following commands show the ordinal, a borrowed tuple field and two different ways of checking a subscript.

```sh
./ava show typed examples/iteration/ordinal-pairs.ava
./ava show ir examples/iteration/ordinal-pairs.ava
./ava show ir examples/iteration/guard-control.ava
./ava show ir examples/iteration/guard-walk.ava
./ava show asm examples/iteration/guard-walk.ava
```

| Section | Program | Result | What to inspect |
|---|---|---:|---|
| 11 | [ordinal.ava](ordinal.ava) | 22 | Skipping the write for 4 still consumes ordinal 1. Compare with the counter that records only writes. |
| 11 | [ordinal-pairs.ava](ordinal-pairs.ava) | 14 | Compare the key, the ordinal and the value. The tests also modify nested fields in place. |
| 11 | [ordinal-rows.ava](ordinal-rows.ava) | 752 | Each row starts again at zero. Contrast that with numbering a single scalar walk across all rows. |
| 12 | [guard-equal.ava](guard-equal.ava) | 42 | The generated equality function uses one proven index for both fixed arrays. |
| 12 | [guard-control.ava](guard-control.ava) | 531 | The ordinary subscript keeps its runtime check. Try changing `v[i]` to `other[i]` or `v[pos]`. |
| 12 | [guard-walk.ava](guard-walk.ava) | 531 | The common header passes its index to the comparison and the body. Find `proven_index` before the borrow. |
| 12 | [guard-exercise.ava](guard-exercise.ava) | 51 | The middle visit continues without adding a digit. The same header parameter supplies the ordinal. |

A proof for a view requires the same index, descriptor and logical axis on the successful edge. Offset multiplication and addition retain their overflow checks. A runtime-selected plane still validates its axis and position separately.

### Failures to try

```sh
./ava check examples/iteration/errors/ordinal.ava
./ava check examples/iteration/errors/refutable.ava
./ava check examples/iteration/errors/terminal.ava
./ava eval examples/iteration/errors/shifted.ava
```

The first three attempt to write an ordinal, bind only one enum variant and reverse an already enumerated sequence. The final program passes checking. Its last access tries to read index 3 of a three-element view.

## Part C · Who owns the next item?

```sh
./ava test examples/iteration
./ava show ir examples/iteration/cursor.ava
./ava show ir examples/iteration/factory.ava
./ava eval examples/iteration/scanner.ava
./ava show asm examples/iteration/scanner.ava
```

| Section | Program | Result | What to inspect |
|---|---|---:|---|
| 13 | [cursor.ava](cursor.ava) | 134 | Compare the explicit [counter](counter.ava). One call site advances the same counter four times. |
| 13 | [cursor-items.ava](cursor-items.ava) | 35 | Each successful request produces one whole pair. The tests also distinguish unit from exhaustion and resume after a propagated error. |
| 14 | [dual.ava](dual.ava) | 12323 | After reading 1, a fresh cursor supplies 123 and the original supplies 23. |
| 14 | [factory.ava](factory.ava) | 234 | Find one call each to `make` and `iter` before the request block. |
| 14 | [cursor-once.ava](cursor-once.ava) | 110 | Look for the two concrete `next` methods. The third call to `count` sees the exhausted integer cursor. |
| 14 | [generic-next.ava](generic-next.ava) | 2 | Substitute the receiver’s second type argument. An integer result leaves `iter` available. A core `Option` result selects `next` and advances the original. |
| 14 | [cursor-gap.ava](cursor-gap.ava) | 474 | The first `None` ends this loop. A second loop obtains 7 at ordinal zero. |
| 14 | [cursor-exercise.ava](cursor-exercise.ava) | 132303 | Change `source.enumerate()` to `source.iter().enumerate()` and compare what remains in the original. |
| 15 | [scanner.ava](scanner.ava) | 6 | Check the occupied prefix, the position after a break, and the spare slot in both the owner and a saved copy. |

A compatible inherent `next(self: &mut Self) -> Option[T]` takes priority. A named cursor needs write access even when its type also has an `iter` method. A collection may provide `iter(self: &Self)` to create a cursor once. The cursor supplies immutable owned items. Only the mutable view in `clear_unused` lends writable slots.

### A separately compiled provider

The client calls `digits`. The generated interface leaves the cursor, the collection and both methods private. The resulting executable targets Linux x86-64.

```sh
src=examples/iteration/cursors
out=$(mktemp -d)
./ava emit obj "$src/shelf.ava" "$out/shelf.o" --as-library --module acme.shelf
cat "$out/shelf.ava"
cp "$src/client.ava" "$out/"
./ava check "$out/client.ava"
./ava emit obj "$out/client.ava" "$out/client.o"
./ava link "$out/client.o" "$out/shelf.o" "$out/app"
```

### Failures to try

```sh
./ava check examples/iteration/errors/cursor-result.ava
./ava check examples/iteration/errors/factory-result.ava
./ava check examples/iteration/errors/immutable-cursor.ava
./ava check examples/iteration/errors/cursor-conflict.ava
./ava check examples/iteration/errors/cursor-parent.ava
```

These check a lookalike `Option`, a factory returning a value without `next`, an immutable cursor, a competing request and access through the original owner during a reborrow. Moving the last example's read after the loop releases the exclusive traversal first.
