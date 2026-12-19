# Function types · Lesson 23

Run these commands from the repository root after Section 3. At this point we can inspect a function type and pass a parameter on to another declaration. Calling through a value and lowering it to IR come later. The examples below use `--no-prelude` so that the listings contain only the declarations in the example.

## What does the caller know?

```sh
cc -std=c17 -Wall -Wextra ava.c -o ava
dir=examples/function-types
./ava show signatures "$dir/signatures.ava" --no-prelude
./ava run "$dir/signatures.ava" --no-prelude
./ava show ast "$dir/apply.ava" --no-prelude
```

In [signatures.ava](signatures.ava), `double` and `add_ten` both have type `fn(i32) -> i32`. Each direct call uses its own default, so the program prints `57`. The Boolean result of `is_even` gives it a different type.

In [apply.ava](apply.ava), find the type of `operation` and the call to `operation(value)`. Section 3 can print this tree. The checker still reports `cannot call local binding 'operation'` if you try to run it.

## Who receives scale?

```sh
./ava show signatures "$dir/outer.ava" --no-prelude
./ava show signatures "$dir/inner.ava" --no-prelude
```

Compare the closing parenthesis in the two results of `select`.

| File | Result type of `select` | Call that supplies `scale` |
|---|---|---|
| [outer.ava](outer.ava) | `(fn(i32) -> i32)` | `select(true) with (scale = 2)` |
| [inner.ava](inner.ava) | `(fn(i32) -> i32 with (scale: i32))` | `operation(21) with (scale = 2)` |

Trace each program by hand with `scale = 3` in `main`. The first selector chooses `identity`, which returns 21. The second chooses `multiply`, which receives 3 when called and returns 63.

## Which spellings mean the same thing?

```sh
./ava show ast "$dir/unit.ava" --no-prelude
./ava show signatures "$dir/unit.ava" --no-prelude
./ava show signatures "$dir/conventions.ava" --no-prelude
```

In [unit.ava](unit.ava), compare the four written types with the checked signature of `receive`. Both `a` and `b` have type `fn() -> void`. Both `c` and `d` have type `fn(void) -> void`. Only the latter pair takes an argument.

In [conventions.ava](conventions.ava), the four types stay distinct. Look for the two independent choices, `unsafe` and `abi "c"`.

## Does the same role match across files?

```sh
./ava show signatures "$dir/roles/main.ava" --no-prelude
./ava show calls "$dir/roles/main.ava" --no-prelude
```

The second command prints `module 0  4:13  accept -> function 2`. The checker compares `f` in [main.ava](roles/main.ava) with `operation` in [support.ava](roles/support.ava). The ordinary parameter names differ, but both function types require a context named `scale`.

To see why the role matters, copy the two files to a temporary directory and change only the role in the caller.

```sh
trial=$(mktemp -d)
cp "$dir/roles/support.ava" "$trial/"
sed 's/scale/bias/' "$dir/roles/main.ava" > "$trial/main.ava"
./ava show calls "$trial/main.ava" --no-prelude
```

This last command should fail at `f` in `support.accept(f)`. The diagnostic shows the expected role `scale` and the supplied role `bias`.
