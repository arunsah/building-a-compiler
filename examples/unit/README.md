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
| [paths.ava](paths.ava) | Run this integer example with `./ava eval examples/unit/paths.ava` to see 42. Add a semicolon after `40` and check the addition with `show calls`. |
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

## Interpreting calls and evaluating constants · Sections 14–16

Try the named arguments in [difference.ava](difference.ava). Which value does `%0` hold in each function?

```sh
./ava show ir examples/unit/difference.ava --no-prelude
./ava eval examples/unit/difference.ava
```

In `main`, `%0` holds 8. The call passes `((), %1, (), %0)`. Inside `difference`, `%0` holds 50. The interpreter prints 42.

Now compare the two views of [ready.ava](ready.ava).

```sh
./ava show eval-ir examples/unit/ready.ava --no-prelude
./ava show ir examples/unit/ready.ava --no-prelude
./ava eval examples/unit/ready.ava
```

In `main`, the compiler removes two completed unit requests and replaces the integer default with `const.i32 42`. The branch destinations move from blocks 3 and 8 to blocks 2 and 6. Both jumps now lead to block 9. The call still supplies two arguments and the program returns 42.

| Example | What to try |
|---|---|
| [availability.ava](availability.ava) | Change `false` to `true`. The compiler cannot read `checked` during compilation. Now change `let` to `const` to execute the call and see the zero divisor error. |
| [local-constant.ava](local-constant.ava) | Inspect `saved` with `show typed`. Move the declaration of `checked` above `const saved` and try the assignment again. |
| [forwarded-constant.ava](forwarded-constant.ava) | Change only the `const` in `main` to `let`. Why does the compiler need `audit` even though `leaf` ignores it? |
| [cached.ava](cached.ava) | Find both requests for `DONE` in `show eval-ir`. The compiler evaluates its initialiser once. |
| [default-dependency.ava](default-dependency.ava) | Replace `mark(())` with `mark()` in the declaration of `READY`. The compiler reports the cycle `READY -> mark.x -> READY`. |
| [overridden-default.ava](overridden-default.ava) | Run the program to get 42. Change `validate(2)` to `validate(0)`. Why does `check` report a zero divisor even though `f(())` supplies its own argument? |

## Native calls · Sections 17–19

With the Section 19 compiler, compare the argument list in the IR with the transfers just before the call to `pick`.

```sh
./ava show ir examples/unit/pick.ava --no-prelude
./ava show asm examples/unit/pick.ava --no-prelude
./ava eval examples/unit/pick.ava
```

The interpreter prints 67. The caller evaluates `g` first, calls `mark` third and passes `f` in `r9`. Look for the store of `g` at `[rsp]` and the corresponding load at `[rbp + 16]` inside `pick`.

| Example | What to try | Result |
|---|---|---:|
| [pick.ava](pick.ava) | Move `checked` after `f` in the signature. Which argument gets the last register? | 67 |
| [padding.ava](padding.ava) | Change `checked: void` to `checked: i32` and pass `x` in place of `()`. Both versions reserve 32 bytes in `main`. Only the second writes to `[rsp + 8]`. | 33 |
| [nested-arguments.ava](nested-arguments.ava) | Compare `main` with [padding.ava](padding.ava). Both reserve 32 bytes. Only the nested call needs two outgoing slots. Change the last argument of `validate` to 0 and see where execution stops. | 33 |
| [shared-frame.ava](shared-frame.ava) | Count the outgoing stack slots for each call. The shorter parameter list determines the space required. | 42 |
| [live.ava](live.ava) | Find the store of 42 before `touch` and the reload after it. | 42 |
| [return-unit.ava](return-unit.ava) | Find both `return.void` instructions in `touch`. Follow each path in the assembly. | 42 |
| [argument-effect.ava](argument-effect.ava) | Replace the first argument to `answer` with `()`. Without the increment, the result becomes 41. | 42 |
| [trace.ava](trace.ava) | Change `inspect(2)` to `inspect(0)` and compare the interpreter and native error locations and caller notes. | 42 |

To run [live.ava](live.ava) as a Linux x86-64 executable, choose a fresh output path.

```sh
./ava build examples/unit/live.ava live --no-prelude
chmod +x live
./live
echo $?
```

The shell prints 42. The executable itself produces no output.

## Calling C · Sections 20–22

A C function can return `void`. Ava gives that call the value `()`. In C, `reset(void)` takes no arguments, so we declare it as `reset()` in Ava. A named unit parameter belongs on an Ava wrapper such as [clear](ffi/clear.ava).

From the repository root, choose fresh output paths. Compile [records.c](ffi/records.c) and [reset.c](ffi/reset.c) for Linux x86-64.

```sh
dir=examples/unit/ffi
clang --target=x86_64-linux-gnu -std=c17 -ffreestanding -O2 -c "$dir/records.c" -o records.o
clang --target=x86_64-linux-gnu -std=c17 -ffreestanding -O2 -c "$dir/reset.c" -o reset.o
./ava check "$dir/together.ava" --no-prelude
./ava show eval-ir "$dir/together.ava" --no-prelude
./ava show ir "$dir/together.ava" --no-prelude
./ava build "$dir/together.ava" records.o together --no-prelude
./ava build "$dir/cleared.ava" records.o reset.o cleared --no-prelude
```

Only the call to `validate(5)` survives in the runtime IR. Try `./ava run "$dir/together.ava" --no-prelude`. The interpreter stops at `record` with `external call requires native execution`. Run the executables on Linux x86-64 to observe both writes and reads.

```sh
chmod +x together cleared
./together
echo $?
./cleared
echo $?
```

The shell prints 42 and then 0. Each program starts with a fresh copy of the C variable `last`.

| Example | C objects to link | What to observe | Exit status |
|---|---|---|---:|
| [clear.ava](ffi/clear.ava) | `records.o reset.o` | Pass one argument to the wrapper and none to C. | 42 |
| [skip.ava](ffi/skip.ava) | None | The compile-time condition skips the external call. | 42 |
| [direct.ava](ffi/direct.ava) | `records.o` | Read back the value saved by a call returning unit. | 42 |
| [cleared.ava](ffi/cleared.ava) | `records.o reset.o` | Follow a call from one C object to another. | 0 |
| [check-both.ava](ffi/check-both.ava) | `records.o` | Both operands of `==` run. The second reads 19 and adds 23. | 42 |
| [reversed.ava](ffi/reversed.ava) | `records.o` | Reversing the operands changes the final write. | 19 |
| [together.ava](ffi/together.ava) | `records.o` | Compare a compile-time unit value with the result of a runtime call. | 42 |
| [unequal.ava](ffi/unequal.ava) | `records.o` | The write runs and the read is skipped. | 0 |

Why does the last example still need a definition of `recorded`? Compare the branch in the runtime IR with the two call relocations in the object file.

```sh
./ava show ir "$dir/unequal.ava" --no-prelude
./ava emit obj "$dir/unequal.ava" unequal.o --no-prelude
llvm-readelf -r unequal.o
./ava link unequal.o records.o unequal
```

The compiler keeps both branches. The linker resolves both calls before the program runs.
