# Function types · Lesson 23

Run these commands from the repository root after Section 5. Use `show calls` to check function bodies and inspect each call. The examples use `--no-prelude` to keep the listings short. Calls from explicitly imported modules still appear.

At this checkpoint `check` and `run` also need IR support for function values. They report `function value lowering is not implemented yet` on those programs. The results below are predictions you can follow by hand until the interpreter supports indirect calls.

## What does the caller know?

```sh
cc -std=c17 -Wall -Wextra ava.c -o ava
dir=examples/function-types
./ava show signatures "$dir/signatures.ava" --no-prelude
./ava run "$dir/signatures.ava" --no-prelude
./ava show ast "$dir/apply.ava" --no-prelude
./ava show calls "$dir/apply.ava" --no-prelude
```

In [signatures.ava](signatures.ava), `double` and `add_ten` both have type `fn(i32) -> i32`. Each direct call uses its own default, so the program prints `57`. The Boolean result of `is_even` gives it a different type.

In [apply.ava](apply.ava), find the type of `operation` in the tree. Then compare the two calls in the last listing.

```text
module 0  4:5  operation -> indirect fn(i32) -> i32
module 0  9:5  apply -> function 1
```

The caller names `apply` directly. Inside `apply` the parameter `operation` supplies the destination. Passing `double` as an argument adds no call of its own.

## What determines the destination?

```sh
./ava show calls "$dir/shadow.ava" --no-prelude
./ava show calls "$dir/select.ava" --no-prelude
./ava show calls "$dir/reassign.ava" --no-prelude
./ava show calls "$dir/defaults.ava" --no-prelude
```

| Example | Follow the call | Expected result |
|---|---|---:|
| [Shadowing](shadow.ava) | The first `double` names the declaration. The second names a local binding containing `add_ten`. | 73 |
| [Calling a result](select.ava) | `select(true)` returns `double`. The next pair of parentheses calls it, shown as `<expression>`. | 42 |
| [Reassignment](reassign.ava) | The two calls through `operation` use different functions of the same type. | 73 |
| [Defaults](defaults.ava) | `answer()` calls a zero-argument wrapper. The two direct calls to `apply` select the default callback and an explicit callback. | 115 |

Try omitting the input after assigning `double`. The type of `operation` still requires one argument. The last command should report `function value expects 1 ordinary argument, got 0`.

```sh
trial=$(mktemp -d)
sed 's/let b = operation(21)/let b = operation()/' "$dir/reassign.ava" > "$trial/arity.ava"
./ava show calls "$trial/arity.ava" --no-prelude
```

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

```sh
./ava show calls "$dir/context.ava" --no-prelude
./ava show calls "$dir/context-order.ava" --no-prelude
```

In [context.ava](context.ava), taking the value of `affine` leaves `scale` to be supplied later. The three calls use 3, 5 and 6 respectively, giving 32 + 52 + 62 = 146. Move the first call outside the inner `with` block in a copy. It needs a provider even though `affine` declares a default.

In [context-order.ava](context-order.ava), the first call supplies `bias` before `scale`. The second computes `bias` before reading the forwarded `scale`. Both calls supply 6, 7 and 1 in parameter order, giving 43 each.

## Which operations can we pass?

```sh
./ava show calls "$dir/unsafe.ava" --no-prelude
./ava show calls "$dir/count.ava" --no-prelude
./ava show calls "$dir/count.ava" --no-prelude --cpu-features +popcnt
./ava show calls "$dir/count.ava" --no-prelude --enable sparse
```

In [unsafe.ava](unsafe.ava), storing `query` is allowed. Calling `invoke` and calling its parameter `operation` each require an unsafe block. Remove either block in a copy to see which call fails. The wrapper has a fixed type, while `raw.syscall` can only be called directly. Executing that system call requires a native Linux program.

In [count.ava](count.ava), locate the two calls in module 0. One names `pop_count` and the other calls a value of type `fn(u8) -> u8`. Each should count four set bits. The CPU feature and the library implementation can change how the calculation is performed while preserving both call forms.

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
