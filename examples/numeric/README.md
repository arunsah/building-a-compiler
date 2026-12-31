# Lesson 52 · Which way do we add the bias?

From the companion root run

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava eval examples/numeric/scores.ava
sh examples/numeric/check.sh
```

Each main returns 42. The driver also checks the embedded tests, three checker errors, one failed precondition and the Linux x86-64 executables on that target.

| Experiment | Change to try |
| --- | --- |
| [Scores](scores.ava) | Change the bias axis to 0. Both grand totals are 42, but the column check catches [20, 22] in place of [18, 24]. |
| [Reshape](reshape.ava) | Keep the same six integers and change the target shape to [2, 3]. The old shape check returns -2. Change its expectation to [2usize, 3usize] too. Row 1 starts with 2 and 3, so the result is 5. |
| [Rank](rank.ava) | Compare a rejected matrix argument with an explicit flat view. Copy one plane of a cube and check the untouched plane. |
| [Predictions](predictions.ava) | Try the four rows from Appendix AC and then change just one column of weights. |
| [Copy](copy.ava) | Change the backing storage to 23 bytes. The single allocation fails before we copy a value. |
| [Strides](strides.ava) | Follow the reversed rows through matrix multiplication. Compare an empty line to zero lines, and sum the middle dimension of a cube. |

The [Ava library](../../lib/std/numeric/numeric.ava) borrows all inputs. `reshape` groups a contiguous rank-one view into shared rows. Pass `&a.flat()` for a dense matrix. For a non-contiguous tile, supply a rank-two destination to `copy_into`. Select one plane at a time for a batch. An extra fixed axis can become part of the inferred element type, so both operations check rank before counting elements or writing a destination. Elementwise operations, dot products and reductions use f32 in logical order. Use checked invocation for runtime shape equalities and inspect the Result for explicit axis and reshape errors. There is no implicit packing or broadcast of the output.
