# Which checks did we select?

Run these commands from the repository root after rebuilding the compiler. Keep the executable beside `lib/` so it can find the runner contexts and [testing functions](../../lib/std/testing/testing.ava).

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava test examples/testing
./ava test examples/testing/math --check
./ava bench examples/testing/math --check
```

The first suite runs three passing tests in the immediate files. Subdirectories contain separate experiments, including deliberate failures. Use `--list` for discovery, `--check` for type checking without execution and plain `ava test` to run the selected tests. The empty benchmark bodies here illustrate discovery. Executing one reports a missing measurement. See [the benchmark guide](../benchmarks/README.md) for complete examples.

## Can the sum hide a mistake?

```sh
./ava eval examples/testing/decimal.ava
```

[decimal.ava](decimal.ava) reuses [Lesson 30's decoder](../outcomes/libraries/digits.ava). Swap the arguments in `example`. The sum stays 4950 because reversing digits rearranges the same 100 answers. Run `./ava test examples/testing/decimal.ava` again. With the arguments exchanged, the first assertion reports 1 where it expected -1. The application still returns 4950.

| Arguments to decode | Sum | First mismatch |
| --- | ---: | ---: |
| `n / 10, n % 10` | 4950 | -1 |
| `n % 10, n / 10` | 4950 | 1 |

For another example compare [adding three observations](../outcomes/constructors/copy.ava) with [checking each one](../outcomes/records/operations.ava). Exchange the two constructors passed to `map_err` in both programs. The first still returns 42 and the second reports 1.

## Which declarations belong to the application?

```sh
./ava test examples/testing/decimal.ava --list
./ava eval examples/testing/names.ava
./ava show ir examples/testing/names.ava
./ava test examples/testing/names.ava --list
./ava bench examples/testing/names.ava --list
```

The decimal file contains a private helper and a test with an explicit result. In [names.ava](names.ava) the application returns 42. Its IR contains only `test`, `bench` and `main`. Both listings show "ordinary identifiers", once as a test and once as a benchmark. Try duplicating the test in the same file to see both declaration locations.

## Which files supply the cases?

```sh
./ava test examples/testing/math --list
./ava test examples/testing/math --list --exact "answer twice"
./ava bench examples/testing/math --list
./ava test examples/testing/math --list --exact two
```

| Selection | Count | Files in listing order |
| --- | ---: | --- |
| All tests | 5 | [arithmetic](math/arithmetic.ava) twice, [extra](math/extra.ava) once, [geometry](math/geometry.ava) twice |
| Exact test label "answer twice" | 2 | arithmetic, geometry |
| All benchmarks | 2 | arithmetic, geometry |
| Exact test label "two" | 1 | extra |

Both arithmetic and extra import [helpers](math/internal/helpers.ava). The directory command selects only immediate Ava files. The two public functions named `answer` remain in their own modules. A folder import would try to combine both names.

```sh
./ava test examples/testing/math/internal --list
./ava test examples/testing/math --list --filter answer
./ava test examples/testing/math/geometry.ava --list --exact answer
./ava test examples/testing/tests --list
./ava eval examples/testing/tests/client.ava
```

The first command finds the helper's own test. The substring filter finds four tests. The single-file exact match finds one. Filters are case-sensitive and mutually exclusive. An empty selection exits with status 2.

The [separate client](tests/client.ava) lists only "public answer" and its ordinary entry point returns 42. It uses a public function, while a test beside a private helper can use that helper directly.

## How does a helper get the runner?

```sh
./ava test examples/testing/tests/forwarding/client.ava
```

The [test](tests/forwarding/client.ava) receives `runner` and passes it to the [helper](tests/forwarding/helper.ava) as `context`. The helper passes the same handle to the assertion as `runner`. The test passes.

Remove `with (runner = context)` from the assertion call in a scratch copy. The checker reports a missing contextual argument for `runner`. To make both calls forward automatically, rename the helper's parameter to `runner` and remove both call-site `with` clauses. Keep the helper's `with (runner: TestContext)` declaration.

## Running tests

```sh
./ava test examples/testing/entries/suite.ava --check
./ava test examples/testing/entries/suite.ava --exact tens
./ava bench examples/testing/entries/suite.ava --check
```

The [entry example](entries/suite.ava) has three tests, an unfinished benchmark and a division by zero in main. All three tests type-check. Only "tens" runs with that filter. The last command deliberately reports an unknown function in the benchmark. To see that filters select execution after checking, introduce a type error in "ones" and repeat the second command.

| Status | Meaning |
|---:|---|
| 0 | The requested operation succeeded |
| 1 | At least one test failed |
| 2 | Invalid request, empty selection, compilation error, unsupported execution or runner error |

## Can the next test still run?

```sh
./ava test examples/testing/recovery/recovery.ava
./ava test examples/testing/recovery/recovery.ava --fail-fast
./ava test examples/testing/recovery/counts.ava --steps 23 --filter count --fail-fast
./ava test examples/testing/recovery/budget.ava --steps 10000
./ava test examples/testing/recovery/native.ava
```

Each command above deliberately exits with 1, except the last which exits with 2.

- [Division](recovery/recovery.ava) passes twice around one fault. With early stopping the third case is left unrun.
- [Counts](recovery/counts.ava) leaves one case unrun and one filtered out. Without early stopping the short loop fits exactly into 23 IR instructions in this compiler.
- [Budget](recovery/budget.ava) gives each case a fresh allowance. The default is 10,000,000 instructions. Ordinary `ava run` is unaffected.
- [Process ID](recovery/native.ava) needs native execution. The interpreter reports the unsupported case and runs the following test.

## What did the assertion compare?

```sh
./ava test examples/testing/evidence/simple.ava
./ava test examples/testing/evidence/once.ava
./ava test examples/testing/evidence/shape.ava
./ava test examples/testing/evidence/digits.ava
```

All four files contain intentional mismatches. [Simple assertions](evidence/simple.ava) show both Boolean and integer values. In [the named argument example](evidence/once.ava), expected is evaluated first and receives mark 1. Actual receives mark 2. The comparison uses only the IDs. Change 8 to 7 to reach the following division. Then compare only the marks to fail two assertions.

[The nested value](evidence/shape.ava) contains unit and an enum with a named payload. [The digit comparison](evidence/digits.ava) reports two 12s at distinct positions. The declared tags are 10 and 90. Look for the names Tens and Ones.

## When is an error a success?

```sh
./ava test examples/testing/recovery/values.ava --exact negative
./ava test examples/testing/outcomes/digits.ava
./ava test examples/testing/outcomes/client.ava
./ava test examples/testing/outcomes/callback.ava
./ava test examples/testing/outcomes/reads.ava
./ava test examples/testing/outcomes/mixed.ava
```

| File | Passed | Failed | What to look for |
|---|---:|---:|---|
| [values](recovery/values.ava) with the filter | 0 | 1 | The runner reports the returned Unexpected(-1). Two cases were filtered out. |
| [digits](outcomes/digits.ava) | 1 | 0 | A colocated helper forwards TestContext and calls private digit. Change the second boundary call to (9, 8) to see the assertion and its caller. |
| [client](outcomes/client.ava) | 2 | 2 | Comparing the expected error succeeds. Propagating it fails the next test. |
| [callback](outcomes/callback.ava) | 1 | 1 | An ordinary error reaches catch. An assertion stops the case inside the anonymous function. |
| [reads](outcomes/reads.ava) | 5 | 0 | Change record(guarded) to early(guarded). Reading index 1 now faults. |
| [mixed](outcomes/mixed.ava) | 2 | 3 | The last case passes after a returned error, an assertion failure and a runtime fault. |

In the mixed suite change only `check_pair(2, 4)` to `check_pair(12, 7)`. The error reaches `catch`, which returns unit. Three tests pass and two fail. With `--fail-fast` both versions stop at the earlier returned error.

## Which inputs expose the mistake?

[Generated checks and regression tests](properties/README.md) compare an exhaustive search with a seeded one. Run `./ava test examples/testing/properties` for all 15 passing tests. The [deliberate division fault](properties/experiments/off-by-one.ava) is in a subdirectory so you can run it separately.
