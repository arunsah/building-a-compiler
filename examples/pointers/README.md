# Raw pointers and byte I/O · Lesson 36

## Sections 1–3 · Which object did we select?

Run these commands from the repository root.

```sh
./ava test examples/pointers
./ava eval examples/pointers/prefix.ava
./ava eval examples/pointers/selected.ava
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
./ava eval examples/pointers/raw/increment.ava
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
./ava eval examples/pointers/raw/calculate.ava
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

Every file in [the Part A errors directory](errors/) should fail `ava check`. Compare [a rejected write to the pointer slot](errors/nested.ava) with [the valid write through its contents](raw/indirect.ava). In [the parameter example](errors/parameter-slot.ava), compare returning `p` with returning its address. A visible local origin survives a [copy inside an enum](errors/alias.ava). The checker makes no lifetime guarantee across arbitrary calls.

## Sections 8–10 · Sharing a selected region

Run `sh examples/pointers/check-regions.sh` from the repository root after compiling `ava.c`. The script runs the interpreter, checks diagnostics, compiles the C control and links Linux x86-64 executables. On Linux x86-64 it also runs them and builds a C host that calls Ava. On macOS it needs Clang with the x86-64 Linux target.

### What does the count measure?

[Row and column](regions/sequences.ava) start at the same byte. Traversing them gives 123 and 147. Only the row can be read as three consecutive bytes. [The layout calculation](regions/layout.ava) explains the stride checks. [Selections](regions/edges.ava) exercises the real operations, including an effectful index, a reversed singleton and an empty suffix.

`ptr.data` returns a read-only pointer and `ptr.data_mut` requires writable storage. Both return the number of innermost elements. In [the pixel grid](regions/grid.ava) six pixels occupy 48 bytes. A successful result for an empty selection is `(null, 0)`. [Zero-sized elements](regions/markers.ava) still have a logical count, but a positive count cannot provide a raw region.

Keep the owner alive and respect the original access permission and extent. Raw pointers do not extend a borrow. [Two selections](regions/extent.ava) can have the same origin and different extents. The [invalid read](regions/errors/extent.ava) is an interpreter-only diagnostic example.

### When can a view become a single axis?

[Write five bytes into one plane](../views/flat/plane.ava), [update a record](../views/flat/records.ava) or [select a runtime width](../views/flat/checked.ava). Flattening preserves the selected storage. A later write through the view changes the original array.

For an uncertain layout, bind the selection once and establish contiguity on every path that reaches `.flat()`. Compare [two successful branches](../views/flat/branches.ava) with [rejoining after failure](../views/flat/errors/recover.ava) and [checking another view](../views/flat/errors/other.ava).

### Which code executes in C?

Compare [the Ava filter](regions/digits.ava) with [the C-backed filter](c/filter.ava). Both keep the same Ava wrapper. Only the implementation of `compact` changes.

```sh
./ava eval examples/pointers/regions/digits.ava
./ava show ir examples/pointers/c/filter.ava
./ava show asm examples/pointers/c/filter.ava
```

`ava run` stops if it reaches a foreign call. [A gapped selection](c/gap.ava) fails the layout check first and returns 42, yet its object still needs `compact`. [A compile-time decision](c/skip.ava) removes that dependency. The [comparison](c/compare.ava) checks the count and the entire buffer for every possible input byte. [Two passes](c/twice.ava) return 23. Restricting the second pass to [the occupied prefix](c/prefix.ava) gives 22.

[First digit](c/first.ava) handles a nullable C result. [Visit](c/callback.ava) passes a data pointer and a C-compatible Ava function to C. The [C host](c/host.c) calls the exported function directly.

## Section 11 · What can we learn from a C declaration?

[The counter](c/counter.ava) uses an opaque type. Compile [its C implementation](c/counter.c) with and without `-DTRACK_CALLS`. Linking either object with the same Ava caller gives 42. The address has a known size even when the target has no Ava layout.

[The request](c/request.ava) describes an actual record. Compare its layout tests with the independent assertions in [request.c](c/request.c). The fields begin at offsets 0, 8 and 16. Exchanging 96 and 32 keeps the size and alignment intact but the provider declines the request. It writes through the `void **` output slot only on success.

```sh
./ava test examples/pointers/c/layout.ava
./ava test examples/pointers/c/request.ava
./ava show layout examples/pointers/c/request.ava
```

## Section 12 · What does the client need?

Build [the provider](interfaces/provider.ava) into an empty directory and copy [the client](interfaces/client.ava) there. The client imports the generated `meter.ava`. It can compile before we supply the implementation of the counter.

```sh
work=$(mktemp -d)
./ava emit obj examples/pointers/interfaces/provider.ava "$work/meter.o" --as-library --module acme.meter
cat "$work/meter.ava"
cp examples/pointers/interfaces/client.ava "$work/"
./ava emit obj "$work/client.ava" "$work/client.o"
```

Keep `client.o` while changing the permission on `request`, swapping the two `usize` fields or removing `@repr("c")`. Each change breaks the old link. [An alias](interfaces/api.ava) preserves the original identity. [A recursive link](interfaces/links.ava) needs a finite symbol name. [Pointer defaults](interfaces/defaults.ava) retain `null`, and [a C output slot](interfaces/storage.ava) uses the same `c.Void` in either import order.

## Section 13 · Which bytes reach Linux?

[The raw request](linux/request.ava) accepts the address of the first selected byte. [The echo program](linux/echo.ava) reads once into four bytes and writes the occupied prefix once. Compare the count passed to each adapter. [The fourth argument](linux/fourth.ava) is an assembly exercise with deliberately unresolved C declarations. [The unused branch](linux/choose.ava) explains why evaluation can still produce 42.

```sh
./ava eval examples/pointers/linux/choose.ava
./ava show ir examples/pointers/linux/echo.ava
./ava show asm examples/pointers/linux/fourth.ava
./ava build examples/pointers/linux/echo.ava "$work/echo"
```

On Linux x86-64, run `chmod +x "$work/echo"` and `printf '4+2' | "$work/echo" | od -An -tx1`. Expect `34 2b 32`. Change only the write length to `capacity` and the spare digit appears as a fourth byte, `39`. This single-transfer exercise reports a short write with status 6.

### Repeating the Part B checks

With `./ava` built, run both scripts from the repository root. On macOS they use Clang to produce Linux objects and check the links. Linux x86-64 also executes the programs, calls Ava from a C host and compares output byte for byte.

```sh
sh examples/pointers/check-regions.sh
sh examples/pointers/check-boundaries.sh
```

## Section 14 · Does zero mean the input ended?

[One transfer](io/once.ava) reads up to four bytes and attempts one write. Exit status 3 reports a short write. [Empty and strided requests](io/probe.ava) exercise the checks that run before a native operation. A zero count from an empty destination tells us nothing about the stream.

```sh
./ava test examples/pointers/io/probe.ava
./ava show ir examples/pointers/io/once.ava
./ava show layout examples/pointers/io/once.ava
```

[Handle](../../lib/std/io/io.ava) borrows a descriptor. It retries interruption and returns `WouldBlock` when the caller must arrange a wait. [The Linux adapter](../../lib/std/os/linux/x86_64/io.ava) decodes each signed result before converting a successful count to `usize`.

## Section 15 · Which bytes should we try again?

[Four bytes](io/four.ava) uses `read_exact` and `write_all`. After premature EOF the command returns 10 plus the number already read. A complete input with an embedded zero is copied in full. On Linux x86-64, try both cases in a fresh directory.

```sh
work=$(mktemp -d)
./ava build examples/pointers/io/four.ava "$work/four"
chmod +x "$work/four"
printf '4+2' | "$work/four"
echo "$?"
printf '4+\000%s' '2' | "$work/four" | od -An -tx1
```

Expect status 13, then the bytes `34 2b 00 32`. A failed completion call reports progress for that invocation. Advance the caller's position once before supplying the remaining suffix.

## Section 16 · Can we read again while output is pending?

[The relay](io/relay.ava) can resume with the same `Pending` and streams. It waits to refill until `sent == used`. Its small blocking entry point returns status 2 if the caller would need to arrange a wait. Inspect `relay` in `./ava show ir examples/pointers/io/relay.ava`. Find the comparison before the read, the slice before the write and the addition on the error path.

## Section 17 · How did three input bytes become two output bytes?

Compare [checked indexing](io/checked.ava), [a local pointer loop](io/digits.ava) and [an external call](io/foreign.ava) to [the C implementation](c/compact.c). All three require consecutive bytes. The first two calculations can run in the interpreter. The first two can use standard streams under `ava run`. The external C call requires a linked Linux x86-64 executable.

```sh
./ava test examples/pointers/io
./ava eval examples/pointers/io/scanner.ava
work=$(mktemp -d)
./ava build examples/pointers/io/digits.ava "$work/digits"
chmod +x "$work/digits"
printf '4+2' > "$work/input"
"$work/digits" < "$work/input" | od -An -tx1
```

[The scanner](io/scanner.ava) sums two digits and returns 6. The filter writes `34 32` in hexadecimal. Compare the four available cells with the three received bytes and the two retained digits. Supplying the entire array to the filter produces `429`. Writing the received count after compaction produces `422`. Both mistakes can exit successfully.

### Repeating the Part C checks

```sh
sh examples/pointers/check-io.sh
```

Run from the repository root with `./ava` built. The script gives temporary copies of the library methods scripted transfers through `with`. It tests interruptions, pauses, short transfers, failure after progress and the state retained across calls. It compares generated interfaces and links one client object with each filter. On macOS it uses Clang to produce the Linux C object. On Linux x86-64 it also checks the output bytes and status of the generated executables, including both wrong-length examples.
