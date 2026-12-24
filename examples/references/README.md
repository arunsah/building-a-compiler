# References and borrowing

Compare `advance(index)` and `advance(&mut index)` when the parameter is `index: &mut usize`. Both borrow the same writable location. An explicit `&index` requests shared access and fails here. A value parameter still receives a copy. Keep the marker on a named local loan.

Run these examples with the Lesson 33 interpreter. From the repository root, compare a writable copy with a loan of the caller's integer.

```sh
./ava run examples/references/cursor.ava
./ava run examples/references/borrow.ava
./ava show typed examples/references/value-type.ava
./ava show ir examples/references/borrow.ava
./ava test examples/references
```

The first two commands print 45 and 55. Both calls return 5. Only the second changes the caller's cursor. In `advance(index)` or `advance(&mut index)` the local `index` keeps type `usize`, the borrow has type `&mut usize` and reading the parameter yields a `usize`. An ordinary `let saved = index` saves the integer. A borrowed parameter may lend its storage to another call.

## Examples

| File | Result | What to look for |
|---|---:|---|
| [returned.ava](returned.ava) | 4 | Return an updated buffer by value |
| [cursor.ava](cursor.ava) | 45 | Change a writable parameter copy |
| [borrow.ava](borrow.ava) | 55 | Write through an exclusive parameter |
| [twice.ava](twice.ava) | 455 | Two calls on copies |
| [twice-borrowed.ava](twice-borrowed.ava) | 656 | Two successive loans of the same integer |
| [operators.ava](operators.ava) | 42 | Keep bitwise AND and names spelled `mut` |
| [inspect.ava](inspect.ava) | 0 | Check the bodies of two uncalled functions |
| [access.ava](access.ava) | 24 | Follow a write with two shared reads |
| [order.ava](order.ava) | 42 | Read an argument before granting exclusive access |
| [forward.ava](forward.ava) | 42 | Lend shared access before lending write access |
| [indirect.ava](indirect.ava) | 42 | Pass a function that accepts a mutable reference |
| [permissions.ava](permissions.ava) | 45 | Compare explicit shared borrowing and an indirect write |
| [snapshot.ava](snapshot.ava) | 109 | Save 10 before replacing it with 99 |
| [value-type.ava](value-type.ava) | 115 | Infer `identity[i32]` and borrow the same input for `inspect` |
| [narrow.ava](narrow.ava) | 4 | Preserve unsigned eight-bit arithmetic |
| [swap.ava](swap.ava) | 42 | Destructure into two independent caller locations |
| [payload.ava](payload.ava) | 42 | Borrow scalar values bound by `match` and `catch` |
| [recursive.ava](recursive.ava) | 42 | Forward one location through 41 invocations of `relay` |
| [required.ava](required.ava) | 42 | Perform the same recursion at compile time |
| [owner.ava](owner.ava) | 82 | Distinguish the original owner from another frame with the same slot |

Compare `show eval-ir` and `show ir` for [required.ava](required.ava). Only the integer survives required evaluation. Run [checks.ava](checks.ava) with `./ava test examples/references`.

## Borrowing parts of a value

The checker follows a path from a binding through fields and indices. Two shared reads may overlap. For exclusive access the checker needs evidence that the locations are separate. For example, `m[i, 0]` and `m[j][1]` have distinct columns even when the rows coincide. Each dynamic index still needs a bounds check.

| File | Result | What to look for |
|---|---:|---|
| [fields.ava](fields.ava) | 42 | Transfer between two fields of one point |
| [adjacent.ava](adjacent.ava) | 62 | Update a neighbouring field during argument evaluation |
| [product.ava](product.ava) | 42 | Read two borrowed array elements |
| [rows.ava](rows.ava) | 42 | Exchange four-element rows |
| [columns.ava](columns.ava) | 42 | Use distinct columns in dynamically selected rows |
| [points.ava](points.ava) | 42 | Use distinct fields at unknown indices |
| [nested.ava](nested.ava) | 42 | Reborrow a field inside a borrowed array element |
| [cube.ava](cube.ava) | 42 | Establish separation on the third axis |
| [saved-index.ava](saved-index.ava) | 54 | Change the index after selecting the first argument |
| [coordinates.ava](coordinates.ava) | 1434 | Compare two saved coordinates in IR |
| [empty.ava](empty.ava) | 42 | Evaluate both coordinates of zero-sized elements |
| [evaluate.ava](evaluate.ava) | 42 | Borrow during required evaluation |

## Generic calls

Run `./ava show ir examples/references/row-callback.ava --no-prelude`. The first and last calls use the same row implementation. The middle call exchanges two integers. Inside each implementation `let saved = a` reads an owned snapshot before the first write.

| File | Result | What to look for |
|---|---:|---|
| [exchange.ava](exchange.ava) | 2413 | Specialise one body for rows and cells |
| [generic.ava](generic.ava) | 62 | Compare a value read with shared and exclusive reborrows |
| [size.ava](size.ava) | 20 | Infer the outer extent and element type from borrowed arrays |
| [aggregate.ava](aggregate.ava) | 42 | Exchange records and complete matrices |
| [box.ava](box.ava) | 42 | Keep a snapshot in a generic structure |
| [apply.ava](apply.ava) | 42 | Infer the borrowed parameter of an anonymous callback |
| [row-callback.ava](row-callback.ava) | 1324 | Reuse the row specialisation through indirect and direct calls |

## Expected errors

Run `./ava check examples/references/errors/conflict.ava`. The note points to the earlier exclusive borrow. Compare [order.ava](order.ava) to see how evaluating the read first avoids the conflict.

The [errors](errors) directory also demonstrates overlapping writes, implicit provider reads, shared writes, attempts to strengthen permission, wrong integer types, explicit shared arguments for exclusive parameters, immutable owners, temporaries, escaping references, passing a loan to a value parameter and unavailable runtime storage during compilation.

Compare [same.ava](errors/same.ava), [prefix.ava](errors/prefix.ava) and [unknown.ava](errors/unknown.ava). The first selects one cell twice. The second borrows both a row and a cell inside it. The third leaves the checker unable to prove separation. An explicit shared borrow of a [projected element](errors/shared-element.ava) cannot grant write permission. In [generic-order.ava](errors/generic-order.ava), moving the nested read before the exclusive grant fixes the conflict.

Run `./ava run examples/references/errors/bounds.ava` to see the row check fail before evaluation of the column. This example passes static checking.

## How long does a borrow last?

Run these examples with `./ava run examples/references/FILE.ava`. Use `./ava show ir` to see when each call borrows its arguments.

| File | Result | What to look for |
|---|---:|---|
| [last-use.ava](last-use.ava) | 45 | Each branch has its own final use |
| [loans.ava](loans.ava) | 42 | Two exclusive loans select different tuple fields |
| [fresh.ava](fresh.ava) | 42 | A loop creates a fresh loan each time |
| [named-row.ava](named-row.ava) | 42 | Changing the index leaves a saved row in place |
| [guarded-rows.ava](guarded-rows.ava) | 3412 | An early return proves the rows differ |
| [guarded-cells.ava](guarded-cells.ava) | 62 | The false edge of `or` preserves both facts |
| [stable-index.ava](stable-index.ava) | 3412 | A snapshot retains its value after an assignment |
| [receiver.ava](receiver.ava) | 42 | Reading the last token finishes before the append |
| [holder.ava](holder.ava) | 42 | Infer the receiver type for two generic methods |
| [selected-receiver.ava](selected-receiver.ava) | 2200 | The receiver is selected before an argument changes the index |
| [cancel.ava](cancel.ava) | 110 | An early return cancels the call |
| [contextual.ava](contextual.ava) | 42 | Three reborrows of the same output |
| [roles.ava](roles.ava) | 42 | A callback takes a contextual reference |
| [scratch.ava](scratch.ava) | 2444 | An override redirects just one reservation |
| [grow.ava](grow.ava) | 42 | A list grows from two slots to four in a six-slot arena |
| [scanner.ava](scanner.ava) | 6 | Scan five bytes into three tokens |
| [recover.ava](recover.ava) | 4 | Inspect the prefix on the returning error path |
| [propagate.ava](propagate.ava) | 147 | An argument propagates an error before the method can run |
| [retry.ava](retry.ava) | 449 | Reuse the output after two failed scans |

The list is a bounded storage experiment. Its offsets are meaningful only inside the same arena. Changing the provider between calls could select unrelated storage.

### Try a conflict

Compare [a loan reused across iterations](errors/next-iteration.ava) with [a fresh loan](fresh.ava). The diagnostic can point to a later use on an earlier line. Compare [a method that holds a shared argument during activation](errors/activation.ava) with [a short peek](receiver.ava). The latter returns an owned integer.

Run `./ava check examples/references/errors/implicit.ava` to see which implicit argument conflicts with the explicit one. Try [an uncalled generic](errors/uncalled.ava), [two loans of one owner](errors/two-loans.ava) and [recovery that falls through](errors/recovery.ava).

### Check the scanner

```sh
./ava test examples/references/scanner.ava
./ava run examples/references/retry.ava
./ava show ir examples/references/contextual.ava
```

The scanner tests check all four token slots, including unused slots. The retry reads `4x2`, stops at the invalid byte, then scans `+234` into the same buffer. The last digit finds a full buffer. The answer encodes the first sum, final count and final sum.

This checkpoint covers source checking, IR and interpretation. Native reference support follows in Part C.
