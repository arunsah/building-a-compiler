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

## Following a pointer through the compiler

[The address tests](addresses.ava) exercise checked storage, movement between calls, snapshots and null checks. Use `show typed` to see which expressions can write, then follow the address through `show ir` and `show asm`.

```sh
./ava check examples/pointers/raw/increment.ava
./ava show typed examples/pointers/raw/slot.ava
./ava show calls examples/pointers/raw/aliases.ava
./ava show ir examples/pointers/raw/increment.ava
./ava run examples/pointers/raw/increment.ava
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

## Section 4 · What does an index select?

* [A row](raw/row.ava) occupies 12 bytes. Move one row forward and back, then compare `beginning[0][1]` with `(*beginning)[1]`. The inner array still has a length. The first index through a raw pointer has only a stride. The result is 42.
* [An indexed update](raw/index.ava) evaluates `pick` once. Replacing `p` inside the right operand leaves the original destination intact. Inspect the shared address on the load and store.
* [Two calls to next](raw/step.ava) select the integer 11. Adding 31 to that saved value gives 242 for the whole program. Replace `+=` with `=` to get 231.

## Sections 5–6 · How long does an address last?

[Two calls](raw/again.ava) return 23 and 99 from separate locals. In [the caller example](raw/caller.ava) the owner of `n` remains alive when `address` returns. Compare [a pointer copied into a field](raw/saved.ava) with [an array copied through a pointer](raw/copy.ava). Only the latter makes an independent snapshot of the elements.

```sh
./ava show eval-ir examples/pointers/raw/calculate.ava
./ava show ir examples/pointers/raw/calculate.ava
./ava run examples/pointers/raw/calculate.ava
```

In [calculate](raw/calculate.ava), replace `let answer` with `const answer` in a copy. Both versions give 42. Only `main` survives in the second runtime IR. Compare the saved [null field](raw/null.ava), [active enum payload](raw/tagged.ava) and [function value](raw/report.ava) with [a leaked address in an array](errors/saved-array.ava).

## Section 7 · Which bytes change?

[Entry](raw/entry.ava) updates the same field in two storage representations. [Widths](raw/widths.ava) uses one-, two- and eight-byte transfers. In [the indexed store](raw/put.ava), change `update(1)` to `update(0)` and the answer changes from 42 to 40. With `update(2)` the checked index fails before the pointer is created.

[Guard](raw/guard.ava) and [order](raw/order.ava) both return 7. Try `attempt(1, 0)` in the second program. The null load fails before the division can run.

[Representation](raw/representation.ava) takes the numerical address path only at runtime. `ava run` diagnoses the reached cast. On Linux x86-64, run the generated executable to observe the round trip.

```sh
./ava show asm examples/pointers/raw/put.ava
./ava build examples/pointers/raw/representation.ava representation
chmod +x representation
./representation
echo $?  # 42
```

The executable checks null, alignment and numerical overflow. The caller must still establish the lifetime, extent, permissions and initialisation of the storage. Forming an address one past a row never authorises reading the next row through it.

## Diagnostics

Every file in [errors](errors/) should fail `ava check`. Compare [a rejected write to the pointer slot](errors/nested.ava) with [the valid write through its contents](raw/indirect.ava). In [the parameter example](errors/parameter-slot.ava), compare returning `p` with returning its address. A visible local origin survives a [copy inside an enum](errors/alias.ava). The checker makes no lifetime guarantee across arbitrary calls.
