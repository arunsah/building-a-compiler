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

At the end of Section 8, all these examples run in the interpreter. Native code generation still stops if a tuple survives in runtime IR. Try `show asm` on the last two examples to see why this distinction matters.
