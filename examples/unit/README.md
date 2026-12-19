# Unit values · Lesson 20, Sections 4–8

From the repository root, rebuild the compiler and inspect a few complete programs.

```sh
cc -std=c17 -Wall -Wextra ava.c -o ava
./ava show ast examples/unit/calls.ava
./ava show signatures examples/unit/parameters.ava
./ava show calls examples/unit/answer.ava
```

The last command checks the function bodies and prints the calls it resolved.

```text
module 0  11:16  validate -> function 0
module 0  11:5  answer -> function 1
```

The call to `answer` supplies three arguments. Its middle argument is the result of `validate(2)`. If we remove that argument, the call no longer matches the declaration.

| Example | What to try |
|---|---|
| [calls.ava](calls.ava) | Compare the argument lists of `mark()`, `accept(())` and `accept((()))`. |
| [blocks.ava](blocks.ava) | Remove the semicolon after the division. The body of `validate` now produces an integer. |
| [paths.ava](paths.ava) | Run this integer example with `./ava run examples/unit/paths.ava` to see 42. Add a semicolon after `40` and check the addition with `show calls`. |
| [bindings.ava](bindings.ava) | Change `var current` to `let current` and try assigning to it again. |
| [comparison.ava](comparison.ava) | Both sides of `==` produce unit. Follow the change to `n` while evaluating the right operand. |
| [parameters.ava](parameters.ava) | Compare an explicit contextual argument with a forwarded one. The innermost provider shadows an integer named `audit`. |
| [answer.ava](answer.ava) | Change `validate(2)` to `validate(0)`. The call still type-checks. The division must fail when it runs. |

At this checkpoint, use `show calls` to check programs with unit values. The commands `check`, `show typed` and `run` also need IR support, which comes later in the lesson.
