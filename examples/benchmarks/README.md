# Running a benchmark in its own process

Build the compiler beside `lib/` and run these commands from the repository root.

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava eval examples/benchmarks/digits.ava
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

Run the native workloads on Linux x86-64. Listing and checking also work on macOS. Directory discovery looks only at the immediate files, so the examples below in subdirectories need a separate command.

```sh
./ava bench examples/benchmarks --raw
./ava bench examples/benchmarks --batch 404 --warmup 2 --samples 5 --raw
```

Each selected case runs in a fresh process. After validation, the automatic run takes three pilot timings at each candidate batch size. Once their median reaches one millisecond, it fixes the count, warms up three times and measures nine batches. If the median stays below the target at 1,048,576 operations, calibration fails.

The second command skips calibration. It runs two untimed batches and measures five more. Predict the final sum by adding four complete cycles of 0 through 99 to the last four inputs.

| Entry | Last four inputs in each batch | Last observation |
| --- | --- | --- |
| [decimal round trip](digits.ava) | 0, 1, 2, 3 | 19,806 |
| [decimal sequence](sequence.ava) | 8, 9, 10, 11 | 19,838 |

The report gives the median, minimum and maximum in ns/op. With `--raw` you also see pilot counts and the elapsed nanoseconds for each measured batch in execution order. Sort the five durations and divide the middle one by 404 to reproduce the median. A batch average cannot tell you how long the slowest individual operation took.

## Choose settings in Ava or on the command line

```sh
./ava bench examples/benchmarks/settings --raw
./ava bench examples/benchmarks/settings --exact "fixed cycle" --batch 800 --samples 7
```

[The fixed cycle](settings/fixed.ava) uses `measure` to call the workload once per index. Doubling the batch from 400 to 800 changes the observation from 19,800 to 39,600. [The odd-number sequence](settings/reset.ava) uses `measure_batch` to give the callback a count and a fresh copy of its initial state. Its one measured batch sums the first 1,024 odd numbers to 1,048,576.

Each command-line flag overrides just the corresponding named argument.

| Argument | Flag | Accepted settings |
| --- | --- | --- |
| `batch` | `--batch` | 1 to 1,048,576. Omit both for automatic calibration. |
| `warmup` | `--warmup` | 0 to 1,000 |
| `samples` | `--samples` | Odd counts from 1 to 31 |

## What does a library client see?

Run the [client](library/client.ava) with the source decoder. Then put the same client beside a generated interface, keeping the relative import path intact.

```sh
src=examples/benchmarks
./ava eval "$src/library/client.ava"
out=$(mktemp -d)
mkdir "$out/library"
cp "$src/library/client.ava" "$out/library/"
./ava emit obj "$src/digits.ava" "$out/digits.o" --as-library --module acme.digits
cat "$out/digits.ava"
./ava check "$out/library/client.ava"
./ava build "$out/library/client.ava" "$out/digits.o" "$out/client"
```

The interpreter prints 73 for the source version. The generated interface exposes `Place`, `BadDigit` and `decode`. The four tests, benchmark and application entry point stay private to the source file. The checker can use the interface alone. Linking also needs the implementation in `digits.o`.

On Linux x86-64, check that the linked client returns the same answer.

```sh
chmod +x "$out/client"
result=0
"$out/client" || result=$?
echo "$result"
```

## Deliberate failures

Each of these commands should exit with status 1.

```sh
./ava bench examples/benchmarks/experiments/failures.ava --batch 400
./ava bench examples/benchmarks/experiments/failures.ava --batch 400 --fail-fast
./ava bench examples/benchmarks/experiments/timeout.ava --timeout-ms 500
./ava bench examples/benchmarks/experiments/rejected.ava
```

[The failure cases](experiments/failures.ava) cover invalid input, a missing measurement, a second request and division by zero during or after measurement. A late failure discards the entire timing report. Only the last case completes, with 83,800. With `--fail-fast` the runner stops after the invalid input.

[The timeout](experiments/timeout.ava) stalls during validation. The deadline covers the entire child process and resets for the next case. The default is 10,000 milliseconds per case.

[The rejected settings](experiments/rejected.ava) include an even sample count, an empty batch and a callback that ignores the requested count. Try repairing just the first case without editing its source.

```sh
./ava bench examples/benchmarks/experiments/rejected.ava --exact "even samples" --samples 5 --batch 400
```
