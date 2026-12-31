# Can we reproduce the failure?

Run from the repository root with the rebuilt compiler beside `lib/`.

```sh
./ava test examples/testing/properties --list
./ava test examples/testing/properties --check
./ava test examples/testing/properties
./ava test examples/testing/properties/digits.ava --filter decimal
./ava test examples/testing/properties --exact 'decimal first error'
./ava eval examples/testing/properties/digits.ava
```

The directory has 15 passing tests. Four live alongside [the decoder](digits.ava). The exact label selects two implementations of the same test, one using [an explicit search](search.ava) and one using [check_property](../../../lib/std/testing/testing.ava). Running the application prints 42.

## Which digit failed first?

[The independent oracle](pairs.ava) checks all 65,536 pairs of numeric bytes and selected values outside that domain. Try exchanging the two `let` lines in `decode`. All 100 valid decimal round trips still succeed. The oracle finds 60,516 errors because both inputs are invalid in 246 × 246 cases.

With seed 31 the first generated pair is (32, 34). The smaller pair (10, 10) still selects the wrong position. [Replay both inputs](replay.ava) to see the expected and actual positions. Restore the original order before running the whole directory again.

## Why does the first test pass?

```sh
./ava test examples/testing/properties/experiments/off-by-one.ava
./ava test examples/testing/properties/experiments/off-by-one.ava --exact 'generated remainder'
./ava test examples/testing/properties/division.ava
```

The first two commands intentionally exit with status 1. In [the faulty loop](experiments/off-by-one.ava), subtraction stops when the remainder equals the divisor. The equation `n == q * d + r` holds for all 8,192 inputs. The bound `0 <= r < d` fails 1,022 times. [Widening before multiplication](arithmetic.ava) keeps a wrapped product from fooling the check.

The generated test reports the first counterexample, counting from 1.

```text
Counterexample { seed = 31, index = 9, original = (156, 12), reduced = (1, 1) }
```

Try `cases = 8` to miss the fault. With 100 cases and `limit = 2`, the search keeps (6, 6). The last test fixes (1, 1) as a regression case. [The corrected loop](division.ava) uses `>=` and passes all four tests.

## Writing a property

- Return the next state and the input from `generate`. Keep the generator and seed together when replaying a failure. The defaults are 100 cases and seed 31.
- Use `permitted` to describe the domain. An invalid generated input fails the test before the property runs. By default every input is allowed.
- Make each false result describe one defect. The reducer can check only the predicate you supply. Here `no_excess` isolates excessive remainders while a separate test checks the full result.
- Return one simpler candidate from `smaller`, or `Option.None` to stop. Reduction stops at a passing or invalid candidate and keeps the last failure. The default reducer offers no candidates. The default limit is 32 attempts. Set it to zero to preserve the original input.
