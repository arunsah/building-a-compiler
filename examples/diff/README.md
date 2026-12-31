# Lesson 53 · How many times did we use the weight?

From the companion root run

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava eval examples/diff/fit.ava
./ava eval examples/diff/gradient.ava
sh examples/diff/check.sh
```

The six-square example returns 91, the unequal product returns 21 and the other four programs return 42. The [library](../../lib/std/diff/diff.ava) records scalar expressions in a fixed-capacity graph. Node numbers are positions local to one graph. Keep the graph beside the positions that describe its outputs. Parameters and gradient buffers remain ordinary arrays or views. Evaluation replaces the output gradient on success and validates all reachable parameter positions first. An update is an explicit call to step.

| Experiment | Check |
| --- | --- |
| [Square](square.ava) | Both edges of x times x contribute. Even an unused NaN branch must stay out of the gradient. |
| [Unequal product](product.ava) | The product of 3 and 7 is 21. Check both slopes in order, 7 and 3. |
| [Matrix](matrix.ava) | Borrow six weights and write the six derivatives into a second matrix for the Appendix AC example. |
| [Branches](branches.ava) | Two input nodes read one slot. Try an earlier root, an exhausted graph or a reversed parameter view. |
| [Fit](fit.ava) and [model](model/line.ava) | Fit the two points (-1, 1) and (1, 5). Predict at 19.5 with the numerical library from Lesson 52. |
| [Central differences](gradient.ava) | Compare both derivatives with an independent f64 expression before and after training. |

The driver checks the interpreter and Linux x86-64 builds, runs the binaries on that target, checks a rejected alias, changes the [schedule](model/schedule.ava) in a copy and removes one derivative term in a separate copy. The changed schedule gives 39. The missing contribution gives -1 from the independent check. A second control changes the right derivative to use the wrong factor. Only the unequal product distinguishes the two operands in the backward pass. Its gradient check returns -1. The original files stay intact.
