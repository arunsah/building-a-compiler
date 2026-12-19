# Unit values · Lesson 20

## Checking the source · Sections 4–8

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

## Inspecting verified evaluation IR · Sections 10–13

Which number identifies a parameter, and which number identifies its value? Compare the declaration of `select` with the first four instructions in its body.

```sh
./ava show eval-ir examples/unit/select.ava --no-prelude
```

The listing includes this function.

```text
fn select(void, i32, void, i32) -> i32 {
entry:
    param.void 0
    %0 = param.i32 1
    param.void 2
    %1 = param.i32 3
    %2 = add.i32 %0, %1
    return.i32 %2
}
```

The parameters keep their positions from 0 to 3. Only `x` and `y` need numbered values. In `main`, look for both calls to `mark` and the two `()` arguments passed to `select`.

Try the same command with each of these files.

| Example | What to look for |
|---|---|
| [relay.ava](relay.ava) | Two instructions and zero numbered values in `relay`. |
| [select.ava](select.ava) | The two calls to `mark` alternate with the two integer constants. |
| [early-return.ava](early-return.ava) | `main` returns 7 before the division or call. Replace `{ return 7 }` with `()` to see both instructions appear. |
| [effects.ava](effects.ava) | One local slot for `n` and three calls to `validate`. Replace the assignment to `checked` with `checked = ()` and trace what happens to the increment. |
| [forwarding.ava](forwarding.ava) | `middle` evaluates the assignment and forwards `audit` to `leaf` without a load or store. |
| [short-circuit.ava](short-circuit.ava) | Follow the false branch. The call to `validate(0)` is in the skipped block. |
| [join.ava](join.ava) | Both branches jump to a common block without passing it a value. |

At this checkpoint, `show eval-ir` verifies and prints the instructions without executing them. For programs using unit, `check`, `show typed`, `show ir` and `run` still need the interpreter changes in the next sections.
