# Iteration and `for` loops · Lesson 35

## Part A · Where does execution resume?

Build the compiler, then run these commands from the checkout.

```sh
cc -std=c17 -Wall -Wextra -pedantic -Werror ava.c -o ava
./ava test examples/iteration
./ava run examples/iteration/labels.ava
./ava show ir examples/iteration/doubling.ava
./ava show ir examples/iteration/search.ava
```

| Section | Program | Result | What to inspect |
|---|---|---:|---|
| 1 | [counter.ava](counter.ava) | 134 | Four calls to `next()` obtain 1 through 4. Replace the break with a continue to count the final request for `None`. |
| 2 | [doubling.ava](doubling.ava) | 11 | Find the single `mul.i32` shared by both paths. |
| 2 | [fibonacci.ava](fibonacci.ava) | 1321 | The tuple update reads both old values before assigning either destination. |
| 3 | [search.ava](search.ava) | 1 | Two jumps carry different `Option[usize]` variants into one block. |
| 4 | [labels.ava](labels.ava) | 12342 | The final digit is the row index. Try continuing the inner loop instead, then try advancing past 8. |
| 4 | [control.ava](control.ava) | 42 | A labelled break carries both coordinates across two nested ranges. |
| 5 | [maximum.ava](maximum.ava) | 3507 | The final continue checks for completion before advancing. |
| 5 | [saved.ava](saved.ava) | 1524 | Both loops start afresh after a single evaluation of the upper endpoint. |
| 6 | [order.ava](order.ava) | 531642 | Compare stepping before reversal with reversal before stepping. |
| 6 | [limits.ava](limits.ava) | 42 | Compare 32640 at compile time and runtime, then check a step wider than the endpoint type. |
| 6 | [product.ava](product.ava) | 154 | Compare three nested ranges with the [earlier matrix product](../views/product.ava). |

Declare a loop label with `outer:`. Both `continue :outer` and `break :outer` name that loop. A plain `break value` supplies a result to the nearest loop, which must be a `loop` expression. In the last test in [control.ava](control.ava), replace `continue :outer` with `break` and watch where the extra 7 appears.

Use `ava run` to inspect a full integer result. A Linux process exit status preserves only the low eight bits. The limits example checks the full sum inside Ava.

### Failures to try

The tests above leave the [errors](errors) folder out of discovery. Check individual files to separate a source error from a failure during execution.

```sh
./ava check examples/iteration/errors/mismatch.ava
./ava check examples/iteration/errors/boundary.ava
./ava check examples/iteration/errors/update-borrow.ava
./ava run examples/iteration/errors/open.ava
./ava run examples/iteration/errors/zero-step.ava
```

The first three reject incompatible break values, a label outside an anonymous function and a write while the update still needs a shared borrow. The last two pass checking. Execution discovers a missing endpoint in a returned range and an invalid step on an empty range.
