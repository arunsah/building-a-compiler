# Array queries, lookup and equality

From the repository root, run the tests in this directory or inspect a single program.

```sh
./ava test examples/arrays/operations
./ava eval examples/arrays/operations/matmul.ava
./ava show eval-ir examples/arrays/operations/folded.ava
./ava show ir examples/arrays/operations/folded.ava
```

## What can the type tell us?

| Program | What to try | Result |
|---|---|---:|
| [queries](queries.ava) | Compare the outer length, rank, shape, element count and byte size of a matrix. | 39 |
| [rank](rank.ava) | Pass a row and a matrix through the same generic declaration. The lengths of the returned shapes differ. | 35 |
| [score](score.ava) | Change the middle extent to zero. The second row still exists and the result becomes 520. | 586 |
| [images](images.ava) | Inspect the four dimensions of a batch of images without visiting every pixel. | 4816935 |
| [receiver](receiver.ava) | Replace the final expression of the argument block with zero. The call can still fail even though its result length is known. | 13 |

## Which coordinate is missing?

| Program | What to try | Result |
|---|---|---:|
| [lookup](lookup.ava) | Inspect the two successful index proofs before the read and the shared branch to `None`. | 42 |
| [empty](empty.ava) | Retrieve an empty row, then try to retrieve a byte from it. | 42 |
| [first](first.ava) | The same `get(0)` can return an optional row or an optional integer. | 42 |
| [staged](staged.ava) | Compare propagation after the first lookup with [eager argument evaluation](errors/eager.ava). | 42 |
| [results](results.ava) | An existing slot can hold an error. Compare `results[i]?` with `results.get(i)?`. | 42 |
| [snapshot](snapshot.ava) | Use `saved.get` for the second lookup. Reading the earlier copy changes 129 to 127. | 129 |
| [callbacks](callbacks.ava) | Select a function and inspect the indirect call. | 42 |

## What counts as equal?

| Program | What to try | Result |
|---|---|---:|
| [keys](keys.ava) | Only IDs matter. Changing the second ID from 9 to 8 reaches the deliberately failing third comparison. | 42 |
| [matmul](matmul.ava) | Compare the whole product with four independently calculated entries. The tests also cover empty dimensions and a rectangular result. | 154 |
| [folded](folded.ava) | Compare the two IR listings. Only the final integer survives in the runtime IR. | 154 |

[Additional tests](checks.ava) exercise generic callers, mutation during lookup, early returns, arrays in function types and default arguments, contextual parameters, tuples, structures and enum payloads.

## Expected failures

Use `./ava check` on the examples in [errors](errors). They cover a missing coordinate, too many axes, an unknown argument name, signed and negative indices, an invalid fixed index, query arguments, a bound method used as a value, different lengths and a missing element equality implementation.

Two examples pass checking and fail under `./ava run`. [Bounds](errors/bounds.ava) checks the receiver of a length query. [Eager](errors/eager.ava) evaluates a failing column expression even though the row is absent.
