# Fixed-size arrays

Run these commands from the repository root. At this checkpoint the interpreter supports literal indices. Variable indices, indexed writes and native array code come later.

```sh
./ava run examples/arrays/shapes.ava
./ava show layout examples/arrays/image.ava
./ava show eval-ir examples/arrays/initialisers.ava
./ava test examples/arrays
```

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

## Which programmes should fail?

Run `./ava check examples/arrays/errors/column.ava`. The [second coordinate](errors/column.ava) is invalid even though a flattened offset of 2 would fit in four elements.

Try changing one thing in each of the other examples. Give the [empty list](errors/empty.ava) an element type, fix a [ragged row](errors/ragged.ava), agree on a [width](errors/width.ava) or match the [return shape](errors/shape.ava). A scalar can initialise a typed binding before a call, but cannot stand in for an [array argument](errors/argument.ava). The remaining examples reject [recursive storage](errors/recursive.ava) and [element count overflow](errors/overflow.ava) before allocation.
