# Anonymous functions · Lesson 24

Run these commands from the repository root. Each file is a complete program. The examples spell out the parameter and result types so you can follow a function from its definition to its call. The listings use `--no-prelude` to keep the function indices easy to compare.

## Who chooses the operation?

```sh
cc -std=c17 -Wall -Wextra ava.c -o ava
dir=examples/anonymous-functions
./ava show ir examples/function-types/apply.ava --no-prelude
./ava show ir "$dir/literal.ava" --no-prelude
./ava run "$dir/literal.ava" --no-prelude
```

Compare [the named version](../function-types/apply.ava) with [the literal](literal.ava). In `main`, `function @double` becomes `function @lambda.1`. The instructions inside `apply` stay the same. Its indirect call passes 21 to the function and receives 42.

```sh
./ava show ast "$dir/two.ava" --no-prelude
./ava show names "$dir/two.ava" --no-prelude
./ava run "$dir/two.ava" --no-prelude
```

In [two.ava](two.ava) the parser finishes both literals before it finishes `main`. Look for indices 1 and 2 in the tree. The module lists only `apply` at 0 and `main` at 3. Both operations have type `fn(i32) -> i32`. The first returns 42 and the second returns 31, giving 73.

## Which scale is visible?

```sh
./ava show typed "$dir/later.ava" --no-prelude
./ava run "$dir/later.ava" --no-prelude
./ava run "$dir/explicit.ava" --no-prelude
```

In [later.ava](later.ava) the body refers to the module constant `scale`, so the result is 42. Try moving `let scale = 3` above the literal. The nearer declaration now hides the constant and the checker reports a capture. [explicit.ava](explicit.ava) passes 3 as an argument instead. The result is 63.

## When does the call happen?

| Program | What to look for | Result |
| --- | --- | ---: |
| [saved.ava](saved.ava) | Bind the function to `twice` and call it later. | 42 |
| [immediate.ava](immediate.ava) | Group the literal and call it immediately. Compare its IR with the saved version. | 42 |
| [nested.ava](nested.ava) | The first call returns a function. The second calls it after the first has returned. | 42 |
| [unit.ava](unit.ava) | The middle argument increments `x` between two reads. The call receives 40, `()` and 2. | 42 |
| [destination.ava](destination.ava) | Evaluating the first argument changes which function the next call will use. | 42 |

```sh
./ava show calls "$dir/nested.ava" --no-prelude
./ava show ir "$dir/destination.ava" --no-prelude
./ava run "$dir/destination.ava" --no-prelude
```

Follow the two loads from `local.0`. The first occurs before the store of the second function. The first call therefore doubles 15, and the second adds 10 to 2.
