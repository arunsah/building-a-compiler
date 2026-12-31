# Lesson 50 · Which record comes next?

From the companion root build the compiler, run two applications and then check all the examples.

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic -O1 ava.c -o ava
./ava eval examples/ordering/frequency.ava
./ava eval examples/ordering/schedule.ava
sh examples/ordering/check.sh
```

Both programs print 42 in the interpreter. The first ranks a completed report. The second cancels one of two jobs due at 10 without losing its neighbour. The driver builds every program for Linux x86-64 and runs the resulting executables on that host. It also generates a separate library interface and checks the clients and expected errors. Copy an individual rejected input to a temporary file with an .ava extension to try it separately.

| Experiment | What to watch |
|---|---|
| [Natural order](natural.ava), [a bound](bound.ava) and [operands](operands.ava) | One three-way comparison, both arguments borrowed, each evaluated once |
| [Derivation](derive.ava), [provider](interface/provider.ava) and [client](interface/client.ava) | Field order, explicit numeric tags and regenerated generic comparisons |
| [Partial order](partial.ava) and [float keys](float-key.ava) | Unordered pairs and an explicit NaNs-last policy |
| [Optional parameters](optional.ava), [relay](relay.ava), [owner](owned.ava), [field](fields.ava) and [prototype](assist.ava) | Where a loan starts, what an absent value owns and which prefix survives |
| [Lines](lines.ava) and [generic length](length.ava) | Fix every coordinate except one. Compare logical lengths across element types |
| [Search](search.ava) and [stable sorting](stable.ava) | First tie, upper bound, strided receivers and optional workspace |
| [Three budgets](budgets.ava) and [jobs](jobs.ava) | Rotation, buffered merging, callbacks and move-only owners |
| [Ranking](rank.ava), [top two](top-two.ava) and [indexed transfer](indexed.ava) | Original logical positions and failure before the first write |
| [Tree](tree.ava) and [internal checks](../../lib/std/collections/internal/tree_map.ava) | Growth, balance, old values, reuse and sorted iteration |

Import the functions you need from [std/sort](../../lib/std/sort/sort.ava). Named arrays and views also accept receiver notation. Use an explicit function call for a selection. Fixed and dynamic lists have their own methods. They swap whole items, including owners. The [phase provider](interface/phases.ava) and [alias client](interface/phase-client.ava) test agreement across two generated interfaces. With derived Order, matching numeric tags alone cannot establish which variant comes first.

The shared [merge](../../lib/std/sort/merge.ava) splits runs if the shorter one does not fit. The [workspace](../../lib/std/sort/workspace.ava) stays with the caller. Sorting never reserves it implicitly. After staging, a missing entry from a custom workspace stops the program with an invariant failure. There is no rollback of writes already made.

A search assumes the order used to prepare its input. A tree key must retain a consistent total order while resident. Replacing a tied key updates the value and keeps the original key. Use [TreeMap](../../lib/std/collections/internal/tree_map.ava) and [TreeSet](../../lib/std/collections/internal/tree_set.ava) for ordered queries. Map and Set keep their existing hash implementations.
