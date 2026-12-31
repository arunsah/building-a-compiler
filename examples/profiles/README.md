# How often did each branch run?

Start at the repository root with a [built compiler](../../README.md#run-a-program). Use a fresh directory for each experiment. Works on macOS and Linux.

```sh
d=$(mktemp -d)
./ava eval examples/sum-even.ava --profile "$d/even.avp"
cat "$d/even.avp"
./ava show ir examples/sum-even.ava
```

The evaluator prints 42. Switching to `run` with a fresh profile path gives status 42 and leaves stdout empty. Both profiles contain the same result and counts. In the file, block 5 takes the true arm 12 times, then the false arm once. Block 10 splits its 12 visits evenly. Follow the block numbers in the IR. Change `<= 12` to `<= 13` in a copy and try again with a new output path.

| Experiment | How to run it | What to check |
|---|---|---|
| [Indirect calls and recursion](calls.ava) | `./ava eval examples/profiles/calls.ava --profile "$d/calls"` | Six calls of `twice`. The call in the constant adds none. |
| [A failed run](fault.ava) | `./ava run examples/profiles/fault.ava --profile "$d/fault"` | Expect a zero divisor diagnostic and no file. |
| [A duplicate at the end](pairs.ava) | `./ava eval examples/profiles/pairs.ava --profile "$d/end" -- pairs 64 last` | Result 1. The comparison at block 20 runs 2,016 times. |
| [A table of seen bytes](pairs.ava) | `./ava eval examples/profiles/pairs.ava --profile "$d/table" -- index 64 last` | Result 1. Block 11 of `indexed` tests 64 bytes. |

The last program accepts `pairs` or `index`, a length from 2 through 256, and `first`, `last` or `none`. It returns 0 for distinct bytes and −1 for invalid arguments. Everything after `--` belongs to the Ava program.

Run `sh examples/profiles/check.sh` for the compiler checks. Run `sh examples/profiles/measure.sh "$d/runs"` for the 24 profiles and a table. The shell script uses `awk` to compare the selected counts with an independent prediction. Neither script is required by the compiler.

## Reading version 1

The first lines are `ava-profile 1` and `result I32`. Each function starts with `function ID SOURCE LINE CALLS SELF NAME`. Its blocks begin with `block PC VISITS WIDTH`. Read the remaining fields according to the next word.

| Exit | Remaining fields |
|---|---|
| `branch` | source ID, line, column, true PC, false PC, true count, false count |
| `jump` | target PC |
| `return` or `fail` | none |

`end FUNCTIONS BLOCKS` gives the record counts. All lines end in LF. A source ID is local to this compilation. A line of zero indicates a generated or unmapped site. Use `./ava show modules` with the same inputs to investigate source files. Number the file rows from zero, skipping folders. IDs and PCs can change with a new build.

A visit counts one trip through the block. Its width counts dispatched instructions including block markers and excluding caller-supplied parameters. SELF is the sum of visits times width across that body. An untaken branch is still present. These counts measure interpreter work. Use a benchmark for elapsed time.

The profile is optional. Its path must be new. It is written after successful interpretation and before the compiler prints the answer. If printing fails the finished profile remains. It includes function names and results, so review a report before sharing it.
