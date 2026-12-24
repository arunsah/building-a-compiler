# Scalar references and borrowing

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

Compare `show eval-ir` and `show ir` for [required.ava](required.ava). Only the integer survives required evaluation. [checks.ava](checks.ava) contains the 14 tests.

## Expected errors

Run `./ava check examples/references/errors/conflict.ava`. The note points to the earlier exclusive borrow. Compare [order.ava](order.ava) to see how evaluating the read first avoids the conflict.

The [errors](errors) directory also demonstrates overlapping writes, implicit provider reads, shared writes, attempts to strengthen permission, wrong integer types, explicit shared arguments for exclusive parameters, immutable owners, temporaries, escaping references, passing a loan to a value parameter and unavailable runtime storage during compilation.

This checkpoint covers ordinary scalar parameters in the checker and interpreter. Borrowing fields or elements, named local loans, generic reference parameters, native emission and library interfaces follow later in Lesson 33.
