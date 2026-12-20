# Keeping two values together

In [Lesson 24](../anonymous-functions/decimal.ava) we used two names to reconstruct 43. In [parts.ava](parts.ava) we keep the same two integers in one value. Which field supplies the tens digit?

Run these commands from the repository root with the compiler built from this checkpoint.

```sh
./ava show ast examples/tuples/parts.ava
./ava show ast examples/tuples/select.ava
./ava show calls examples/tuples/nested.ava
./ava run examples/tuples/parts.ava
```

The last command prints `43`. In [select.ava](select.ava), read the tree for `parts.1.0` from the name outwards. The first selection gives us `(10,)`. The second gives us `10`. Try removing the comma after `10` and use `show calls` to check the programme. Which selection fails?

## Where does the function get its type?

| Compare | What to look for |
| --- | --- |
| [shapes.ava](shapes.ava) | Compare `()`, `(42)`, `(42,)` and `((),)` in the syntax tree. |
| [job.ava](job.ava) and [inferred.ava](inferred.ava) | Move the type annotation from the pair to the parameter. Both calls have the same signature. |
| [callbacks.ava](callbacks.ava) | Two fields hold different functions with the same type. The inner call supplies the argument of the outer call. |
| [widths.ava](widths.ava) | The annotation on the pair determines the width of the first addition. |
| [nested.ava](nested.ava) | The first field expects a function taking a `u8`. Only one of the two additions supplies that type. |

For `nested.ava`, the checker reports the call at the opening parenthesis.

```text
module 0  7:23  <expression> -> indirect fn(u8) -> u8
```

Replace `job.0(job.1.0)` with `job.0(job.1.1)` and repeat `show calls`. The checker can reject the `i32` argument before evaluating either addition.

## What happens before we select a field?

```sh
./ava show eval-ir examples/tuples/effect.ava --no-prelude
./ava run examples/tuples/effect.ava
./ava show ir examples/tuples/skip.ava --no-prelude
```

In [effect.ava](effect.ava), locate both additions before the constructor and the selection of field zero. The first field holds 21 and the counter reaches 22. In [skip.ava](skip.ava) the first field returns from `main`. Can you find a division in the instructions?

| Try this file | Look for | Result |
| --- | --- | ---: |
| [effect.ava](effect.ava) | Selecting one field after evaluating both | 2122 |
| [skip.ava](skip.ava) | A return inside the first field | 7 |
| [wide.ava](wide.ava) | The high halves of two 64-bit integers | 12 |
| [saved.ava](saved.ava) | A copy that survives 10,001 swaps of the original | 4334 |

## Which pair reaches the next block?

```sh
./ava show ir examples/tuples/digits.ava --no-prelude
./ava show ir examples/tuples/crossed.ava --no-prelude
./ava run examples/tuples/crossed.ava
```

In [digits.ava](digits.ava) both jumps supply one pair to the same block. In [crossed.ava](crossed.ava) each branch fixes the width of a different field. Find `add.u8` and `add.u16`, then work out why the pairs are `(4, 7)` and `(1, 0)`.

| Try this file | Change one thing | Original result |
| --- | --- | ---: |
| [digits.ava](digits.ava) | Return 7 from the first branch. How many jumps still carry a pair? | 4334 |
| [crossed.ava](crossed.ava) | Add the annotation `pair: (u8, u16)` and compare the IR. | 4710 |
| [once.ava](once.ava) | Pass `false` and check how often the condition runs. | 1143 |
| [shift.ava](shift.ava) | Pass `true`, then widen the literal in the other branch to `7u16`. | 42 |

## What survives compile-time evaluation?

```sh
./ava show eval-ir examples/tuples/shared.ava --no-prelude
./ava show ir examples/tuples/shared.ava --no-prelude
./ava show typed examples/tuples/empty.ava --no-prelude
./ava show ir examples/tuples/runtime-job.ava --no-prelude
./ava show ir examples/tuples/computed-job.ava --no-prelude
```

The initialiser in [shared.ava](shared.ava) calls `count` once. Each read of `PARTS` reconstructs the pair from the saved values. Find the two constructors in the runtime body of `main`. Where did the loop go?

| Try this file | Look for | Result |
| --- | --- | ---: |
| [shared.ava](shared.ava) | One calculation shared by two projections | 42 |
| [cache.ava](cache.ava) | A forward reference and a later read of the same pair | 42 |
| [probe.ava](probe.ava) | An earlier `let` supplying both inputs to a local `const` | 42 |
| [empty.ava](empty.ava) | A saved pair with two unit fields | 42 |
| [defaults.ava](defaults.ava) | A module constant and a parameter default using different tuples | 46 |
| [runtime-job.ava](runtime-job.ava) | An indirect call to the function stored in `JOB` | 42 |
| [computed-job.ava](computed-job.ava) | The same call evaluated while compiling `main` | 42 |

Try `show asm` on the last two examples. In `runtime-job.ava`, find the indirect call through the address saved in the first field. In `computed-job.ava`, find the constant 42 in `main`. Which version needs a body for `double` in the executable?

## Which fields change during an update?

Run [update.ava](update.ava) and read the answer as two pairs of digits. The saved pair is 43. The new pair is 98. What would the last digit be if we took both fields from the earlier copy?

```sh
./ava run examples/tuples/update.ava
./ava show ir examples/tuples/compound.ava --no-prelude
./ava run examples/tuples/compound.ava
```

| Try this file | What to follow | Result |
| --- | --- | ---: |
| [update.ava](update.ava) | Writing the first field preserves the change to the second. | 4398 |
| [compound.ava](compound.ava) | The addition uses the saved 3 and the new 5. Change `+=` on `item.0.1` to `=` and try again. | 43785 |
| [replace-job.ava](replace-job.ava) | Replacing a pair supplies a type for both a new callback and its argument. | 14 |
| [unit-field.ava](unit-field.ava) | Assigning to a unit field still calls `validate`. | 8 |

## When does a name come into scope?

Compare `let (x, y) = (1, x)` with two consecutive declarations. The pattern introduces both names together, after the entire initialiser has run. Which `x` does each version read?

```sh
./ava run examples/tuples/scope.ava
./ava show ir examples/tuples/constant-pattern.ava --no-prelude
```

| Try this file | What to follow | Result |
| --- | --- | ---: |
| [unpack.ava](unpack.ava) | A nested pair, a singleton and an ignored pair in one pattern | 43 |
| [scope.ava](scope.ava) | The outer `x` remains visible while the ignored expression increments `n`. | 1541 |
| [typed-pattern.ava](typed-pattern.ava) | A single annotation gives both fields their types. | 14 |
| [constant-pattern.ava](constant-pattern.ava) | One required calculation supplies 1 and 3. The middle increment still runs. | 13 |

## What if the names already exist?

In [fibonacci.ava](fibonacci.ava), replace `(a, b) = (b, a + b)` with `a = b` followed by `b = a + b` on the next line. Which value of `a` reaches the addition? The modified loop gives 512.

```sh
./ava run examples/tuples/fibonacci.ava
./ava run examples/tuples/interrupted.ava
./ava show ir examples/tuples/destinations.ava --no-prelude
```

| Try this file | What to follow | Result |
| --- | --- | ---: |
| [fibonacci.ava](fibonacci.ava) | Return `b` instead of `a` to see the next number, 89. | 55 |
| [exchange.ava](exchange.ava) | The call swaps two parameters. The caller still has its original `scale`. | 424 |
| [interrupted.ava](interrupted.ava) | A `break` skips the final writes, preserving the earlier increment. Compare 37 with 43. | 3743 |
| [destinations.ava](destinations.ava) | The destination supplies one width. The two branches supply the others. | 41 |

## How soon can a comparison stop?

In [order.ava](order.ava), find both stores to `n` after its initialisation. They precede the first `eq.i32`. Move the same calculation into a `const` and inspect the runtime instructions again.

```sh
./ava show ir examples/tuples/order.ava --no-prelude
./ava show ir examples/tuples/required-comparison.ava --no-prelude
./ava show ir examples/tuples/compare.ava --no-prelude
./ava run examples/tuples/different.ava
```

| Try this file | What to follow | Result |
| --- | --- | ---: |
| [order.ava](order.ava) | Constructing the two unit fields records the evaluation order. | 12 |
| [required-comparison.ava](required-comparison.ava) | Only the integer constant and the return remain in the runtime body. | 12 |
| [compare.ava](compare.ava) | The IR contains three equality tests. Only the first executes. | 0 |
| [different.ava](different.ava) | Change the first field on the right from 5 to 4. Both writes still execute, but the answer becomes 0. | 55 |

## Where does the executable keep a pair?

```sh
./ava show asm examples/tuples/frame.ava --no-prelude
./ava show ir examples/tuples/score.ava --no-prelude
./ava show mir examples/tuples/score.ava --no-prelude
./ava show asm examples/tuples/score.ava --no-prelude
./ava run examples/tuples/nested-swap.ava
```

In `frame.ava`, find `sub rsp, 112` in the prologue of `main`. The last two occupied slots hold the mutable pair. Change `var` to `let` and look for `sub rsp, 80`. The local and the load that copied it each accounted for two eight-byte slots.

In `score.ava`, follow the two jumps to `block12`. Both paths write to the same two destinations, `[rbp - 80]` and `[rbp - 88]`. Find the `movzx` after the addition. Why does the first field contain 4 when the addition produced 260?

| Try this file | What to follow | Result |
| --- | --- | ---: |
| [frame.ava](frame.ava) | The original pair and the saved copy occupy different slots. | 43 |
| [score.ava](score.ava) | Change both calls to `score(false)` to take the other branch and obtain 40. | 42 |
| [nested-swap.ava](nested-swap.ava) | The unit field occupies zero words. The saved pair still contains 4 and 3 after the exchange. | 45 |

## Is getting 43 enough?

```sh
./ava run examples/tuples/decimal.ava
./ava run examples/tuples/remainder.ava
```

| Try this file | Change one thing | Original result |
| --- | --- | ---: |
| [decimal.ava](decimal.ava) | Remove the exchange. The saved pair still gives 43, but the check for 34 fails. | 43 |
| [remainder.ava](remainder.ava) | Replace `(n / d, n % d)` with `(3, 13)`, then with `(429496733, 9)`. Which check rejects each pair? | 43 |

To run the generated executable on Linux x86-64, use a fresh directory for the output.

```sh
out=$(mktemp -d)
./ava build examples/tuples/decimal.ava "$out/decimal" --no-prelude
chmod u+x "$out/decimal"
"$out/decimal"
echo $?
```

The exit status is 43. For larger answers, use `./ava run` to see the complete integer. The shell reports only the low eight bits of the exit status.
