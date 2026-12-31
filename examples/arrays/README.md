# Fixed-size arrays

Run these commands from the repository root. See [Native array storage and indexing](native/README.md) to compare the interpreter and Linux x86-64 backend. See [Passing and returning arrays](calls/README.md) for direct and indirect calls, snapshots and result storage.

```sh
./ava eval examples/arrays/shapes.ava
./ava show layout examples/arrays/image.ava
./ava show eval-ir examples/arrays/initialisers.ava
./ava eval examples/arrays/median.ava
./ava show ir examples/arrays/update.ava
./ava test examples/arrays
```

See [Compile-time values and dimensions](parameters/README.md) for generic lengths, inference and dependent defaults.

See [Array queries, lookup and equality](operations/README.md) for recoverable indexing, comparing complete arrays and multiplying matrices at compile time or runtime.

See [Arrays across a library boundary](libraries/README.md) to compile a matrix provider and its client separately, change a default and try an incompatible shape.

Test discovery visits the immediate files in a directory. To run all 66 tests, select each group and the matrix provider explicitly.

```sh
for group in examples/arrays examples/arrays/parameters examples/arrays/operations \
             examples/arrays/native examples/arrays/calls examples/arrays/libraries/provider/matmul.ava
do
    ./ava test "$group" || break
done
```

Compare [append](append.ava) with [scanner](scanner.ava). Running `./ava eval examples/arrays/append.ava` returns `-3`. The helper advances the count to one but writes the digit into its own copy of the buffer. The caller still sees `Token.Empty` at position zero.

## What does the shape tell us?

| Example | Look for | Result |
|---|---|---:|
| [readings](readings.ava) | Five observations and 31 available positions. Start with a presorted prefix. | 140 |
| [shapes](shapes.ava) | Both ways to write a matrix type and both ways to select a scalar | 18 |
| [image](image.ava) | A padded cell takes eight bytes. Each row takes 24. | 56 |
| [widths](widths.ava) | The additions give 4, 4 and 260. | 268 |
| [effects](effects.ava) | An empty fill still evaluates its seed. An empty list has no seed. | 4 |
| [initialisers](initialisers.ava) | Two fills, five list constructors and five increments | 5 |
| [zero](zero.ava) | An empty row and a unit element both have valid indices. | 2 |
| [early-return](early-return.ava) | The second expression returns before the list can be completed. | 7 |

In [image](image.ava), move `active` directly after `version`. Inspect the offsets again. The array still starts at byte 4 and the record shrinks to 52 bytes.

## Which values survive?

| Example | Look for | Result |
|---|---|---:|
| [saved](saved.ava) | Replace a matrix and keep the old second row. | 51 |
| [revisit](revisit.ava) | A loop revisits one fill instruction. The first copy must survive. | 1 |
| [swap](swap.ava) | Both right-hand rows come from the original matrix. | 72 |
| [records](records.ava) | Replace an array field after copying its cells. | 47 |
| [packet](packet.ava) | A saved enum carries a record containing an array of records. | 50 |
| [returns](returns.ava) | Two runtime calls and a precomputed row have separate storage. | 57 |
| [frames](frames.ava) | An array survives 80 recursive calls. | 42 |
| [destructure](destructure.ava) | Extract a row and two scalars from a constant tuple. | 42 |
| [callbacks](callbacks.ava) | A constant array keeps the body of `twice` reachable. | 42 |
| [fill](fill.ava) | A single seed initialises 65,536 integers. | 42 |

```sh
./ava show ir examples/arrays/revisit.ava
./ava show ir examples/arrays/callbacks.ava
./ava show ir examples/arrays/fill.ava
```

In the first listing, find the fill inside the loop. If a store copied only the offset of that result, the next iteration would overwrite the saved row. The [tests](checks.ava) check this independently of the matrix replacement.

## Which position do we read or write?

| Example | Look for | Result |
|---|---|---:|
| [cell](cell.ava) | Compare the IR for `m[row, col]` and `m[row][col]`. Check the row against 2 and the column against 3. | 42 |
| [dispatch](dispatch.ava) | `identity[i32]` specialises a function. `operations[i]` selects a callback. | 42 |
| [coordinate](coordinate.ava) | The second coordinate replaces the matrix. The saved row survives. | 26 |
| [row](row.ava) | Editing a row copy leaves the matrix unchanged until we assign the row back. | 37 |
| [nested](nested.ava) | Follow structure fields, a variable row and a fixed column to a single cell. | 42 |
| [update](update.ava) | The load and store use the same checked position. Change `+=` to `=` to get 702. | 722 |
| [indexed](indexed.ava) | An effectful index runs once. The right operand reads another element. | 104 |
| [branch](branch.ava) | One compound update runs at compile time. The other returns before its store. | 57 |
| [markers](markers.ava) | Both expressions run even though a unit element occupies zero bytes. | 2 |
| [median](median.ava) | Sort the five observations and preserve their original order in a copy. | 140 |
| [scanner](scanner.ava) | Scan the bytes of `4 + 2` into four slots and sum the digits among three tokens. | 6 |

In the median example, change `let used = count` to `let used: usize = 31`. Sorting the unused zeros into the observations changes the answer to 0. All the accesses are still in bounds.

## Which programmes should fail?

Run `./ava check examples/arrays/errors/column.ava`. The [second coordinate](errors/column.ava) is invalid even though a flattened offset of 2 would fit in four elements.

Try changing one thing in each of the other examples. Give the [empty list](errors/empty.ava) an element type, fix a [ragged row](errors/ragged.ava), agree on a [width](errors/width.ava) or match the [return shape](errors/shape.ava). A scalar can initialise a typed binding before a call, but cannot stand in for an [array argument](errors/argument.ava). The remaining examples reject [recursive storage](errors/recursive.ava) and [element count overflow](errors/overflow.ava) before allocation.

An index needs the [right type](errors/index-type.ava). Writes also require a [mutable binding](errors/immutable.ava) and a value of the [selected type](errors/row.ava).

Compare the same invalid column during [required evaluation](errors/required.ava) and [execution](errors/runtime.ava). The second file passes `check` and fails in `run`.

```sh
./ava check examples/arrays/errors/required.ava
./ava check examples/arrays/errors/runtime.ava
./ava eval examples/arrays/errors/runtime.ava
./ava eval examples/arrays/errors/first-index.ava
./ava eval examples/arrays/errors/markers.ava
```

In [first-index](errors/first-index.ava) the invalid row prevents both `column()` and `value()` from running. Change `write(2)` to `write(1)` to reach the first zero divisor. Then make `column()` return 2 to reach the second. Even [unit elements](errors/markers.ava) require an in-bounds index.
