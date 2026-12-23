# Running a benchmark in its own process

Build the compiler beside `lib/` and run these commands from the repository root.

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava run examples/benchmarks/digits.ava
./ava test examples/benchmarks/digits.ava
./ava bench examples/benchmarks --list
./ava bench examples/benchmarks --check
```

[The decoder](digits.ava) shares one file with its application, four tests and one benchmark. The application returns 42. The benchmark checks all 100 decimal inputs and the first input of the next cycle. Change `i % 100` to `i % 101` to see why input 100 matters. The round-trip test and the independent benchmark validation both catch the change.

## Did the call survive compilation?

```sh
./ava show ir examples/benchmarks/inspection/folded.ava
./ava show ir examples/benchmarks/inspection/runtime.ava
./ava show asm examples/benchmarks/inspection/runtime.ava
```

[The const example](inspection/folded.ava) returns a precomputed 42. Look for the call to `decode` in [the let example](inspection/runtime.ava). In the benchmark, one operation includes reducing the index, splitting the digits and handling the result. The batch accumulates each answer into a signed 64-bit sum.

## Follow the observations

Native execution requires a Linux x86-64 host. Listing and checking also work on macOS.

```sh
./ava bench examples/benchmarks
./ava bench examples/benchmarks --exact "decimal sequence"
```

The compiler builds one executable for the selection. Each benchmark runs once in a fresh child process. At this checkpoint the runner validates once, runs two batches of two operations each and reports the last observation. Timing comes in the next section.

| Entry | Inputs in each batch | Last observation |
| --- | --- | --- |
| [decimal round trip](digits.ava) | 0, 1 | 1 |
| [decimal sequence](sequence.ava) | 8, 9 | 17 |

Use `measure` for one operation per index. Use `measure_batch` to receive the count and a fresh copy of the initial state. The sequence validation also checks a four-operation batch beginning at 8. Its sum is 38.

## Deliberate failures

The directory scan skips these nested examples. Each command below should exit with status 1.

```sh
./ava bench examples/benchmarks/experiments/failures.ava
./ava bench examples/benchmarks/experiments/failures.ava --fail-fast
./ava bench examples/benchmarks/experiments/timeout.ava --timeout-ms 250
```

[The first file](experiments/failures.ava) rejects invalid input, a missing measurement and a second request. Two more entries divide by zero, one during the workload and one after it. Only the final entry completes, with 21. With `--fail-fast` the runner stops after the invalid input.

[The second file](experiments/timeout.ava) stalls during validation. The deadline covers the entire child process and resets for the next case. The default is 10,000 milliseconds per case.
