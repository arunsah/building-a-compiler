# Raw pointers and byte I/O · Lesson 36

## Sections 1–3 · Which object did we select?

Run these commands from the repository root.

```sh
./ava test examples/pointers
./ava run examples/pointers/prefix.ava
./ava run examples/pointers/selected.ava
./ava show ir examples/pointers/selected.ava
./ava show layout examples/pointers/layout.ava
```

* [The occupied prefix](prefix.ava) gives 6. Including the spare digit gives 15. After a shorter read the same buffer holds three possible sums.
* [Two selections](addressable.ava) begin at 11. Their second elements are 21 and 12, so `main` returns 9.
* [The checked update](selected.ava) returns 142. Find the single call to `choose`, the check against the view length and the borrow of the selected cell. Start `calls` at 1 to see why the fourth cell of the array is out of bounds for the view.
* [The layout of a link](layout.ava) occupies 16 bytes. Its pointer starts at offset 8. The compiler can calculate this layout without following the link.

## Checking raw expressions

This intermediate compiler can check the new expressions and show their types and calls. A check labelled `front end only` stops before required evaluation and lowering. Execution of the programs in `raw/` comes later in Part A.

```sh
./ava check examples/pointers/raw/increment.ava
./ava show typed examples/pointers/raw/slot.ava
./ava show calls examples/pointers/raw/aliases.ava
```

| Example | What to inspect |
|---|---|
| [Increment](raw/increment.ava) | A fixed pointer binding permits a write through `*mut i32`. |
| [Permission](raw/permissions.ava) | The copy in `saved` still designates the first integer after `input` changes. |
| [Types](raw/types.ava) | Pointer types occur in a generic record, an enum, a tuple, an array, a callback and a contextual parameter. |
| [Stars](raw/stars.ava) | Compare `2 * *p`, `values[*index]` and the identifier `mut`. |
| [Matrix](raw/matrix.ava) | Compare the types of `matrix`, `row` and `cell`. Only the first element of each object starts at the same byte. |
| [Selected storage](raw/places.ava) | The checked view and the call to `choose` also appear in [selected.ava](selected.ava). |
| [Aliases](raw/aliases.ava) | Both spellings of the borrow use the same specialisation of `expose`. The local `from_mut` is ordinary Ava code. |
| [Slot](raw/slot.ava) | An address of the pointer binding allows us to change which integer it designates. |
| [Two levels](raw/indirect.ava) | `**slot` writes the integer while the pointer slot remains read-only. |

Every file in [errors](errors/) should fail `ava check`. Compare [a rejected write to the pointer slot](errors/nested.ava) with [the valid write through its contents](raw/indirect.ava). In [the parameter example](errors/parameter-slot.ava), compare returning `p` with returning its address. A visible local origin survives a [copy inside an enum](errors/alias.ava). The checker makes no lifetime guarantee across arbitrary calls.
