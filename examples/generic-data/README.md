# Generic structures · Lesson 29

Run these commands from the repository root after building the compiler. The interpreter prints the full result of `main`. A Linux exit status keeps only the low byte.

```sh
./ava show calls examples/generic-data/entries.ava --no-prelude
./ava show layout examples/generic-data/layout/entries.ava --no-prelude
./ava show typed examples/generic-data/inference/widths.ava
./ava run examples/generic-data/defaults/exercise.ava
```

## Which values share a type?

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Two competitions](entries.ava) | 34 | Exchange the span arguments to get 22. Both spans score 42. |
| [Projections](cursor-fields.ava) and [destructuring](cursor.ava) | 42 each | Read 20 and 22 from successive counters. Pass the original cursor twice to get 40. |
| [Nested pattern](pattern-widths.ava) | 42 | The leading unit takes no cells. The position of `n` depends on the width of `T`. |
| [Two paths to one declaration](imports/main.ava) | 42 | `Card[T = u8]` and `cards.Entry[u8]` share a type. The score comes from [the defining module](imports/cards.ava). |

## How much space do the fields need?

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Nested cells and entries](layout/entries.ava) | 42 | Use `show layout` to find the three fields of `Examples` at offsets 0, 4 and 12. Exchange the arguments of `Pair[u8, Task]` to see the cycle through `Pair.item`. |
| [Generic offset query](layout/offsets.ava) | 48 | The same field path gives 4 for a byte entry and 8 for a span entry. |
| [A callback returning a larger step](layout/deferred.ava) | 16 | `Step[u64]` stores a value and a code address. The first call needs a 24-byte result. Inspect both layouts without expanding every possible successor. |

## What determines the type?

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Integer widths](inference/widths.ava) | 271 | The addition gives 4 in `u8` and 260 in `u16`. A typed local supplies the third entry's type through shorthand. |
| [Blocks and literals](inference/scope.ava) | 49 | A block changes `item`. The expected type identifies the owner of `.{ item }`. |
| [A partially known argument](inference/hint.ava) | 42 | The parameter identifies `Entry`. The field determines the type argument to `read`. |
| [Nested input](inference/nested.ava) | 260 | The second field determines the width of an addition in the first. |
| [A callback written first](inference/callback.ava) | 42 | Look for `Convert[u16, bool]` in `show typed`. The comparison determines the output. |
| [Partial and named type arguments](inference/arguments.ava) | 42 | Supply either the input or the output explicitly. Compare the two inferred types. |
| [Evaluation order](inference/effects.ava) | 62 | `right` saves 2 before `left` saves 6. The IR arranges the saved values in field order. |

## When is a default calculated?

```sh
./ava show eval-ir examples/generic-data/defaults/rounds.ava
./ava show ir examples/generic-data/defaults/rounds.ava
```

The evaluation IR contains two calculations of `Round.entry_bytes`. Look for the constants 12 and 8 in the runtime IR.

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Two rounds](defaults/rounds.ava) | 128 | Exchange the round declarations. Each application keeps its own size. |
| [A bound supplies zero](defaults/zero.ava) | 42 | Compare the default type, an expected type and a supplied value. |
| [Explicit value inside a default](defaults/finite.ava) | 6 | Change the inner literal to `Marker[T] {}` to make the calculation depend on itself. |
| [The width exercise](defaults/exercise.ava) | 272 | Change `let b: Entry[u16] = .{` to `let b = Entry {` to get 16. Both entries still occupy eight bytes. |
