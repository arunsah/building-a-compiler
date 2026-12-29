# What did that field selection cost?

From the companion root, keep both compilers beside the same library tree. Build the Lesson 55 compiler as `before` and the Lesson 56 compiler as `ava`. Set the shell variable `PREVIOUS` to the commit or tag for Lesson 55. With that revision available locally, run

```sh
(
set -eu
: "${PREVIOUS:?Set PREVIOUS to the Lesson 55 checkpoint}"
git rev-parse --verify "$PREVIOUS^{commit}"
git show "$PREVIOUS:ava.c" | cc -x c -std=c17 -I. - -o before
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
sh examples/projections/check.sh
python3 -B examples/projections/measure.py ./before ./ava
)
```

An empty `PREVIOUS` would make `git show :ava.c` read the index. The script rejects identical binaries and requires Python assertions. At this checkpoint the `__ava_0_width` row should change from `(96, 6, 0)` to `(48, 0, 0)`. Confirm that change before timing.

Use the actual preceding checkpoint when replaying a later integrated compiler. The tests check six interpreter results and build each Linux executable. Native execution and the optional `--time` argument require Linux x86-64. Add `--integrated` only in a tree that also contains the dependency and numerical examples and their libraries.

| Program | Question |
| --- | --- |
| [Graph](graph.ava) | Does selecting both ends of a nested span need two copies of the span? |
| [Model](model.ava) | Can we read three integer fields straight from the incoming slots? |
| [Compact model](compact.ava) | What changes when an array gives the parent a byte layout? |
| [Snapshot](snapshot.ava) | Does an old value survive an assignment to a mutable parameter? |
| [Operands](operands.ava) | Can a correct addition read the same slot twice? Does a unary operation read the second field? |
| [Nested](nested.ava) | Can we skip a unit field and keep the right input across two calls? |

The [verifier checks](verify.py) build a temporary compiler. They damage four frame plans and six scalar transfers after instruction selection. Each must be rejected before any assembly is printed. In `width` both inputs are valid addresses, but the order matters. In `twice` both reads legitimately name the same field.

Read one line from [the measuring script](measure.py) at a time. `text` counts bytes in the emitted ELF .text section. `frames` adds the fixed reservations across the printed bodies once each. `max` reports the largest single reservation. Neither measures peak stack usage. `pairs` counts adjacent full-word frame loads through rax followed by frame stores from rax. `movsb` counts repeated byte-copy instructions. Function detail rows show reservation bytes, pairs and movsb. Counts describe the generated code, including paths that may never execute.

With `--time`, the [C driver](cost.c) checks sixteen inputs for each exported wrapper, warms up and reports nine batches per process. Each batch makes 1,048,576 calls. The measuring script runs before, after, after, before and prints the median and nine observations in nanoseconds per wrapper call. Output checks and the unchanged compact case matter more than a small difference on a shared machine.
