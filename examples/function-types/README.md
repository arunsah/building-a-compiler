# Function types · Lesson 23

Run the commands in order from the repository root with the Lesson 23 compiler. Keep the same shell open. A few examples deliberately fail, so leave `set -e` off while following along. Use `show calls` to see how the checker resolved a call, then `show ir` to see which operations remain for the interpreter. The examples use `--no-prelude` to keep the listings short. Calls from explicitly imported modules still appear.

You can check, interpret and compile calls through function values. The native examples target Linux x86-64. The [system call example](unsafe.ava) checks successfully and stops at the system call if you try to interpret it.

## What does the caller know?

```sh
cc -std=c17 -Wall -Wextra ava.c -o ava
dir=examples/function-types
./ava show signatures "$dir/signatures.ava" --no-prelude
./ava eval "$dir/signatures.ava" --no-prelude
./ava show ast "$dir/apply.ava" --no-prelude
./ava show calls "$dir/apply.ava" --no-prelude
./ava show ir "$dir/apply.ava" --no-prelude
./ava eval "$dir/apply.ava" --no-prelude
```

In [signatures.ava](signatures.ava), `double` and `add_ten` both have type `fn(i32) -> i32`. Each direct call uses its own default, so the program prints `57`. The Boolean result of `is_even` gives it a different type.

In [apply.ava](apply.ava), find the type of `operation` in the tree. Then compare the two entries in `show calls`.

```text
module 0  4:5  operation -> indirect fn(i32) -> i32
module 0  9:5  apply -> function 1
```

The caller names `apply` directly. Inside `apply` the parameter `operation` supplies the destination. Find `function @double` in `main` and `call_indirect.i32` in `apply`. Passing `double` as an argument adds no call of its own. The program prints 42.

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

Both programs print 42 as written. Change `scale = 2` to `scale = 3` in each copy of `main`. The first selector chooses `identity`, which returns 21. The second chooses `multiply`, which receives 3 when called and returns 63.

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

## When is the destination chosen?

```sh
./ava show eval-ir "$dir/order/saved.ava" --no-prelude
./ava eval "$dir/order/saved.ava" --no-prelude
./ava eval "$dir/order/inside.ava" --no-prelude
```

In [saved.ava](order/saved.ava), the first load saves `double` in `%1`. Evaluating the argument overwrites `local.0` with `add_ten`. The first call still uses `%1` and returns 42. The next load reads `add_ten`, giving 31 and a total of 73. In [inside.ava](order/inside.ava), the inner call returns 21 before the outer call doubles it.

| Try | What to look for | Result |
|---|---|---:|
| [An expression as the callee](order/once.ava) | Choosing the function increments the counter once. | 43 |
| [Two branches](order/join.ava) | Both paths feed one call through a block parameter. | 73 |
| [Return from the callee expression](order/callee-return.ava) | Only one branch reaches the call. | 7 |
| [Return from the argument](order/argument-return.ava) | The load remains, but the call disappears. | 7 |
| [Unit argument and result](order/unit.ava) | Find `call_indirect.void %0((), %1)`. Change the divisor to zero to see why the call must execute. | 42 |

## Which frame receives the result?

```sh
./ava show ir "$dir/frames/twice.ava" --no-prelude
./ava eval "$dir/frames/twice.ava" --no-prelude
./ava eval "$dir/frames/repeat.ava" --no-prelude
./ava eval "$dir/frames/recursive.ava" --no-prelude
./ava eval "$dir/frames/relay.ava" --no-prelude
```

[Two invocations of apply](frames/twice.ava) use the same indirect call instruction. The first returns 42 to `main`'s `%2`, the second returns 31 to `%5`. The sum is 73. In [repeat.ava](frames/repeat.ava), the first `add_ten` returns 32 before the next invocation starts. Compare that with [recursion](frames/recursive.ava), where each caller waits for the next one to return. Both programs print 42.

[relay.ava](frames/relay.ava) returns a local function through two helpers and prints 42. Change `relay(true)` to `relay(false)` to select the [external declaration](frames/remote.ava). Checking still succeeds. The interpreter stops at `operation(21)` after both helpers have returned. Why does the linker still need [the external provider](outside/provider.ava) when `relay(true)` returns the local function? Run `./ava show ir "$dir/frames/relay.ava" --no-prelude`. With `let`, both branches of `choose` survive, including the load of `remote.double`. The interpreter follows only the selected branch. The linker has to fill in the address in the other branch too.

In a copy alongside [remote.ava](frames/remote.ava), change `let operation` to `const operation` and leave `relay(true)` unchanged. The runtime IR now contains only `main` and the local `double`. The indirect call remains, and this version builds without the provider.

## Which bodies survive compilation?

```sh
./ava show eval-ir "$dir/keep/answer.ava" --no-prelude
./ava show ir "$dir/keep/answer.ava" --no-prelude
./ava show ir "$dir/keep/selected.ava" --no-prelude
./ava show ir "$dir/keep/exercise.ava" --no-prelude
```

| Example | What survives in runtime IR? | Result |
|---|---|---:|
| [Calculate an answer](keep/answer.ava) | Only `main` returning 42. | 42 |
| [Select a function](keep/selected.ava) | `main` obtains a reference to `double` and calls it. Change `const` to `let` to keep both choices and the selector. | 42 |
| [A known let binding](keep/bare.ava) | An unused reference to `double` remains. Try initialising `op` with `choose(true)`. | 42 |
| [Parameter-dependent constants](keep/dependent.ava) | An addition of 42 and 31. Change `const b` to `let b` to see why a runtime body for `apply` cannot calculate its local constant. | 73 |
| [Module constant](keep/module.ava) | The chosen function. Selecting the other branch would request the unfinished constant. | 42 |
| [A callback as a default](keep/default.ava) | A reference to `double` passed to `pick`. Try replacing `pick(double)` with `pick()` to introduce a cycle. | 42 |
| [One callback, two phases](keep/exercise.ava) | One indirect call to `add_ten`. Change `let b` to `const b` and look for the remaining addition. | 52 |

## Does POPCNT remove the function?

```sh
./ava show target-ir "$dir/keep/direct.ava" --no-prelude --cpu-features +popcnt
./ava show target-ir "$dir/count.ava" --no-prelude --cpu-features +popcnt
./ava show target-ir "$dir/count.ava" --no-prelude --cpu-features +popcnt --enable sparse
```

In [direct.ava](keep/direct.ava), `pop_count.u8` replaces the only call. In [count.ava](count.ava), a saved reference keeps the portable body available for the indirect call. With `--enable sparse`, the library supplies an ordinary Ava function and both call instructions remain. The interpreter prints 4 for the first program and 8 for the second.

## Where does the processor find the destination?

Run the commands from the repository root. Use a fresh output directory each time. Ava leaves existing output files alone.

```sh
dir=examples/function-types
out=$(mktemp -d)
./ava show bytes "$dir/address/compose.ava" --no-prelude
./ava build "$dir/address/compose.ava" "$out/compose" --no-prelude
```

In [compose.ava](address/compose.ava), find `ff 55 f8` and `ff 55 f0`. The first call reads the address of `add_ten` from `[rbp - 8]`. The second reads the address of `double` from `[rbp - 16]`. Try swapping the functions in `main`. The instructions in `compose` stay the same, but the result changes from 42 to 32.

| Try with `show bytes` | What to look for |
|---|---|
| [Short displacement](address/short.ava) and [long displacement](address/long.ava) | Moving one binding puts the address at −136 instead of −128. The call grows from three bytes to six. |
| [Returning a function](address/returned.ava) | The first call returns a full address in `rax`. The second uses the saved address. |
| [Seventh integer](address/seventh.ava) | The unit argument takes no register. Look for 40 on the stack. |
| [Signed result](address/narrow.ava) | Adding 1 to 127 in `i8` gives −128. Sign extension preserves that value before the caller adds 170. |

## Which instruction needs a relocation?

Use the same `$out` directory that holds `compose`. The commands use LLVM tools on macOS. On Linux x86-64 with GNU tools, substitute `readelf` for `llvm-readelf` and `cc` for `clang --target=x86_64-linux-gnu`.

Build the [provider](outside/provider.ava) separately. Compare its generated interface with the [copy used by the clients](outside/math.ava). The two files should match.

```sh
src="$dir/outside"
./ava emit obj "$src/provider.ava" "$out/math.o" --as-library --module acme.math --no-prelude
cmp "$out/math.ava" "$src/math.ava"
for client in address both saved constant; do
    ./ava emit obj "$src/$client.ava" "$out/$client.o" --no-prelude
    llvm-readelf -Wr "$out/$client.o"
    ./ava link "$out/$client.o" "$out/math.o" "$out/$client"
done
./ava link "$out/math.o" "$out/address.o" "$out/reversed"
llvm-readelf -x .got "$out/address" "$out/reversed"
./ava build "$src/unused.ava" "$out/unused" --no-prelude
./ava build "$dir/frames/relay.ava" "$out/math.o" "$out/relay" --no-prelude
```

Each external address load needs a `GOTPCREL` relocation. Each direct external call needs a `PLT32` relocation. An indirect call reads a stack slot.

| Client | GOTPCREL | PLT32 | Indirect calls |
|---|---:|---:|---:|
| [Pass the address to apply](outside/address.ava) | 1 | 0 | 1 |
| [Use the name and the saved value](outside/both.ava) | 1 | 1 | 1 |
| [Save once with let](outside/saved.ava) | 1 | 0 | 2 |
| [Use a constant twice](outside/constant.ava) | 2 | 0 | 2 |

The four clients in the table each need one GOT slot for `double`. Reversing the object order changes the address in that slot. In [unused.ava](outside/unused.ava), no address survives in runtime IR. Change `const` to `let` and try building again without `math.o`.

For a C provider, compile [c-double.c](outside/c-double.c) as an x86-64 Linux object. Compare [c-both.ava](outside/c-both.ava) with [both.ava](outside/both.ava). Both make one direct call and one indirect call.

```sh
clang --target=x86_64-linux-gnu -O2 -ffreestanding -fno-asynchronous-unwind-tables -c "$src/c-double.c" -o "$out/c-double.o"
./ava build "$src/c-both.ava" "$out/c-double.o" "$out/c-both" --no-prelude
```

On Linux x86-64 each program below should exit with 42. The loop records the exit status immediately after each run.

```sh
for name in compose address both saved constant reversed unused relay c-both; do
    chmod +x "$out/$name"
    exit_code=0
    "$out/$name" || exit_code=$?
    printf '%s returned %s\n' "$name" "$exit_code"
done
```

## How far can the trace go?

Both examples deliberately divide by zero. [The local callback](trace/local.ava) gives two caller notes. [The external callback](trace/external.ava) uses the [Lesson 22 provider](../ava-libraries/trace/provider.ava). Its trace ends after the call to `divide` inside the library.

```sh
./ava build "$dir/trace/local.ava" "$out/local" --no-prelude
./ava emit obj examples/ava-libraries/trace/provider.ava "$out/trace.o" --as-library --module acme.trace --no-prelude
cmp "$out/trace.ava" "$dir/trace/trace.ava"
./ava build "$dir/trace/external.ava" "$out/trace.o" "$out/external" --no-prelude
```

Run these executables on Linux x86-64. Each exits with status 1. Compare the first trace with `./ava eval "$dir/trace/local.ava" --no-prelude`. The interpreter can identify `divide` at the indirect call site.

```sh
chmod +x "$out/local" "$out/external"
"$out/local"
"$out/external"
```

## What does a separately compiled client remember?

Follow [a private callback across two objects](libraries/README.md#what-has-to-agree-at-link-time). Change the order of two context parameters inside its type and inspect the linker's diagnostic. Then [relink an unchanged client](libraries/README.md#which-object-supplies-the-default) after changing a default, a call inside the library or the implementation of a public alias. [Forwarding the default](libraries/README.md#which-public-name-can-the-client-use) shows which names must travel together.

## What crosses the C boundary?

[Follow a private callback into C](callbacks/README.md#does-c-need-the-name), then [check a returned function before using it](callbacks/README.md#when-is-a-missing-callback-detected). Compare [the same calculation in Ava and C](callbacks/README.md#one-calculation-three-arrangements) and [see what the C host observes](callbacks/README.md#what-happens-to-a-c-host).
