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

This checkpoint covers ordinary parameters in the checker and interpreter. Named local loans, native emission and library interfaces follow later in Lesson 33.
