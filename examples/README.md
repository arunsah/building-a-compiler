# Ava by example

Each listed entry point is a complete programme. Some programmes import helper files. The result column gives the value of `main`. Run these commands from the repository root with the compiler for the lesson you are reading.

```sh
cc -std=c17 -Wall -Wextra ava.c -o ava
./ava check examples/arithmetic.ava
./ava eval examples/arithmetic.ava
```

The last command prints `42`. From Lesson 61, use [`eval` to display a result and `run` to observe the process status](execution/README.md). The shell sees only the low eight bits of an integer result, which matters for [power.ava](functions/power.ava). At earlier checkpoints, `run` displays the result.

Use [the console examples](console/README.md) to print a greeting, double a number and read one line.

To see how often a branch runs, try the [interpreter profiles](profiles/README.md).

## Values and control flow

The six original Part I examples keep their lesson paths. The files in `values/` explore the same language rules in isolation.

| Try this file | Look for | Result |
|---|---|---:|
| [return-42.ava](return-42.ava) | Entry point and explicit return | 42 |
| [expression.ava](expression.ava) | Binary literal and multiplication before addition | 42 |
| [arithmetic.ava](arithmetic.ava) | `const`, `let`, `var`, type annotation and compound assignment | 42 |
| [const-input.ava](const-input.ava) | A compile-time calculation using a known immutable value | 42 |
| [sum-even.ava](sum-even.ava) | Loop, remainder and conditional accumulation | 42 |
| [nested-loops.ava](nested-loops.ava) | Which loop handles `break` and `continue` | 8 |
| [bits.ava](values/bits.ava) | Masking, shifting and converting a byte to an integer | 3 |
| [block-result.ava](values/block-result.ava) | Shadowing and the final expression of a block | 43 |
| [short-circuit.ava](values/short-circuit.ava) | How `and` can skip a division | 0 |

## Functions · Lesson 11

Use the completed Lesson 11 compiler for these examples. Start with [square.ava](functions/square.ava) for a first call or [tiles.ava](functions/tiles.ava) for the complete lesson example.

| Try this file | Look for | Result |
|---|---|---:|
| [square.ava](functions/square.ava) | Calling a later declaration and returning a final expression | 42 |
| [named-arguments.ava](functions/named-arguments.ava) | Supplying arguments out of order and omitting a default | 42 |
| [evaluation-order.ava](functions/evaluation-order.ava) | Source order of evaluation and parameter order at the call | 4 |
| [mutable-parameter.ava](functions/mutable-parameter.ava) | A `var` parameter changes its private copy | 42 |
| [compile-time.ava](functions/compile-time.ava) | Two compile-time calls with different arguments | 85 |
| [dependent-defaults.ava](functions/dependent-defaults.ava) | How an explicit argument ends a chain of default requests | 29 |
| [parity.ava](functions/parity.ava) | Mutual recursion and Boolean results | 1 |
| [power.ava](functions/power.ava) | Recursive exponentiation by squaring | 8192 |
| [narrow-integers.ava](functions/narrow-integers.ava) | Wrapping, widening and nested calls | 42 |
| [stack-arguments.ava](functions/stack-arguments.ava) | The seventh and eighth arguments on Linux x86-64 | 28 |
| [tiles.ava](functions/tiles.ava) | Named arguments, defaults, recursion and compile-time execution | 42 |

## Follow a call through the compiler

```sh
./ava show signatures examples/functions/tiles.ava
./ava show eval-ir examples/functions/tiles.ava
./ava show ir examples/functions/tiles.ava
./ava show asm examples/functions/tiles.ava
```

Find `tile_side` in the signatures and evaluation IR. It disappears from runtime IR because the compiler already computed `side`. Change `const side` to `let side` and compare the last two listings again.

## One program, several files

Start with [modules/main.ava](modules/main.ava) and [modules/math.ava](modules/math.ava). Run `./ava eval examples/modules/main.ava` from the repository root. The result is `42`. Which file supplies the default value of `factor`?

The [module examples](modules/README.md) cover imports, aliases, visibility, shared dependencies, compile-time calls and stack traces.

## Importing a folder

Run [folders/main.ava](libraries/folders/main.ava) for `42` and [folders/shared.ava](libraries/folders/shared.ava) for `25`.

```sh
./ava show modules examples/libraries/folders/shared.ava
./ava show calls examples/libraries/folders/shared.ava
./ava show names examples/libraries/folders/main.ava
```

Both calls to `square` reach the same function. In the last listing, look for the re-export in [math/math.ava](libraries/folders/math/math.ava). The folder publishes `square` once and keeps both private `multiply` helpers separate. Compare importing `"./math"` with importing [the explicit interface](libraries/folders/math.ava) as `"./math.ava"`. Both versions of the first program return `42`.

## Finding libraries

The [library examples](libraries/README.md) compare local paths with named roots, show how to override the bundled library directory and follow a re-export through `std.math.square`. Two programs require `--library` arguments shown in the guide.

## Contextual parameters

The [context examples](contexts/README.md) compare ordinary and contextual calls, defaults, argument order and the resulting machine code. Start with [two named settings](contexts/contextual/explicit.ava) and try [the counter experiment](contexts/contextual/order.ava).

## Intrinsic declarations · Lesson 15

Use the inspection commands to follow a declaration from its source file to a call. The completed Lesson 15 compiler runs all the examples below.

```sh
./ava show signatures examples/intrinsics/distance.ava
./ava show ast examples/intrinsics/distance.ava
./ava show calls examples/intrinsics/alias.ava
./ava eval examples/intrinsics/ordinary.ava
```

In [distance.ava](intrinsics/distance.ava), look for the operation that counts the differing bits after XOR. In [alias.ava](intrinsics/alias.ava), follow `ones(value = ...)` back to the public declaration in [bits.ava](intrinsics/bits.ava). The parameter name survives the import. [ordinary.ava](intrinsics/ordinary.ava) returns `42` because both functions have ordinary Ava bodies.

| Program | What to look for | Result |
|---|---|---:|
| [distance.ava](intrinsics/distance.ava) | Count the differing bits in two bytes | 3 |
| [hamming.ava](intrinsics/hamming.ava) | Call the public library function that combines XOR and population count | 3 |
| [alias.ava](intrinsics/alias.ava) | Call an imported intrinsic by its alias | 4 |
| [ordinary.ava](intrinsics/ordinary.ava) | Follow ordinary functions named `intrinsic` and `pop_count` | 42 |
| [counts.ava](intrinsics/counts.ava) | Compare a required calculation with a runtime call | 49 |
| [widths.ava](intrinsics/widths.ava) | Count a negative byte and both halves of a 64-bit value | 11 |
| [timing.ava](intrinsics/timing.ava) | Combine a default, a constant and a forwarded bonus | 13 |
| [once.ava](intrinsics/once.ava) | One evaluation of the argument and three set bits | 13 |
| [compare.ava](intrinsics/compare.ava) | Compare every byte with the shift loop | -1 |

Try these commands from the repository root. In the last two runs, any result from 0 through 255 identifies the first byte where the counts differ.

```sh
./ava show eval-ir examples/intrinsics/timing.ava
./ava show ir examples/intrinsics/timing.ava
./ava eval examples/intrinsics/compare.ava
./ava eval examples/intrinsics/compare.ava --enable sparse
```

In `timing.ava`, the default for `base` supplies eight even though the contextual parameter `bonus` that follows it has no default. Of the three calls to `count`, only the one that computes the bonus remains in the runtime IR. In a copy, change `score()` to `score(4u8)`. The result falls from 13 to 9.

For `compare.ava`, use the interpreter to identify a failing byte. A Linux exit status of 255 could mean either success (−1) or a mismatch at byte 255. For a native pass/fail check, make a copy called `check-bytes.ava`. Change `return i as i32` to `return 1` and the final `return -1` to `return 0`. On x86-64 Linux with POPCNT support, both exit statuses should be zero.

```sh
./ava build check-bytes.ava check-portable
./ava build check-bytes.ava check-special --cpu-features +popcnt
chmod +x check-portable check-special
./check-portable
echo $?
./check-special
echo $?
```

### Comparing portable and target IR

```sh
src=examples/libraries/verify.ava
./ava show ir "$src" --cpu-features +popcnt
./ava show target-ir "$src" --cpu-features +popcnt
./ava show target-ir "$src" --cpu-features +popcnt --enable sparse
```

The portable listing calls both `pop_count` and `square`. In the second listing, look for `pop_count.u8` and the remaining call to `square`. The third listing keeps both calls because the sparse implementation is an ordinary Ava function.

Try [once.ava](intrinsics/once.ava) with the first two commands. The increment happens before the count in both listings.

### From the library to machine code

```sh
src=examples/intrinsics/hamming.ava
./ava eval "$src"
./ava show asm "$src"
./ava show bytes "$src" --cpu-features +popcnt
./ava show bytes "$src" --cpu-features +popcnt --enable sparse
```

The interpreter returns `3`. With `+popcnt`, look for `popcnt eax, eax` inside `hamming_distance`. The sparse build keeps the loop. Change `let distance` to `const distance` in a copy to see both calls disappear from the runtime IR.

You can inspect these listings on any compiler host. Run a specialised executable only on x86-64 Linux with POPCNT support.

## Sharing constants across modules · Lesson 16

Start with the two clients of [flags.ava](constants/flags.ava). The first reads `flags.ACTIVE`. The second imports the same declaration as `count`.

```sh
./ava check examples/constants/main.ava --no-prelude
./ava eval examples/constants/main.ava --no-prelude
./ava eval examples/constants/second.ava --no-prelude
```

Expect `check ok`, `2` and `42`. Follow the calculation through the compiler.

```sh
./ava show names examples/constants/imports.ava --no-prelude
./ava show eval-ir examples/constants/main.ava --no-prelude
./ava show ir examples/constants/main.ava --no-prelude
./ava show asm examples/constants/main.ava --no-prelude --cpu-features +popcnt
```

The evaluation IR contains the call to `pop_count`. The runtime IR uses `const.u8 2` and the assembly contains `mov rax, 2`. Even with POPCNT enabled the calculation has already finished.

### When does the addition or call happen?

```sh
./ava show ir examples/constants/direct.ava --no-prelude
./ava show target-ir examples/constants/direct.ava --no-prelude --cpu-features +popcnt
./ava show ir examples/constants/probe.ava --no-prelude
```

In `direct.ava`, the ordinary call survives in the runtime IR. Enabling POPCNT replaces it with `pop_count.u8` in the target IR. Compare this with `main.ava`, where the compiler already knows the answer.

In `probe.ava`, look for both `add.i32` and `const.i32 42`. The compiler could calculate `y` using the value of `x`, even though the addition for `x` remains in the runtime IR.

### Examples and expected results

| Try this file | What to look for | Result |
|---|---|---:|
| [local.ava](constants/local.ava) | The original calculation inside `main` | 2 |
| [direct.ava](constants/direct.ava) | The same bit count performed at runtime | 2 |
| [main.ava](constants/main.ava) | A public constant computed from a private mask | 2 |
| [second.ava](constants/second.ava) | A client that adds 40 to the imported value | 42 |
| [imports.ava](constants/imports.ava) | A qualified name, an alias and a re-export through [api.ava](constants/api.ava) | 2 |
| [three.ava](constants/three.ava) | Three reads of one declaration inside another initialiser | 6 |
| [shadow.ava](constants/shadow.ava) | A local `ACTIVE` and a separate `MASK` in each file | 42 |
| [types.ava](constants/types.ava) | Addition in `u16` compared with widening a byte after addition | 42 |
| [buffer.ava](constants/buffer.ava) | Forward references from `BUFFER_SIZE` to `KIB` | 4 |
| [sum.ava](constants/sum.ava) | Two mutable locals in a loop compute one immutable result | 21 |
| [nested.ava](constants/nested.ava) | An inner initialiser updates the outer calculation's local storage | 42 |
| [probe.ava](constants/probe.ava) | A local `const` reads a known `let` binding from Appendix T | 42 |
| [diamond.ava](constants/diamond.ava) | Both branches share `BASE` | 42 |
| [cycle.ava](constants/cycle.ava) | An annotated type and an untaken read | 42 |
| [recursive.ava](constants/recursive.ava) | A different local `part` for each call | 42 |
| [default.ava](constants/default.ava) | An explicit argument breaks a cycle involving a default | 42 |
| [context.ava](constants/context.ava) | The first call supplies 7, the second uses the default of 42 | 84 |
| [plus.ava](constants/plus.ava) | `show ir` retains the addition in `main` | 3 |
| [next.ava](constants/next.ava) | Moving the addition into `NEXT` leaves a literal in `main` | 3 |
| [request.ava](constants/request.ava) | The [Linux module](../lib/std/os/linux/linux.ava) selects the [x86-64 request numbers](../lib/std/os/linux/x86_64/numbers.ava). The program returns the request number for `getpid` without asking for a process ID. | 39 |

To compare errors, try these edits in separate copies in the same directory and run `./ava check` on each file.

- In `cycle.ava`, remove `: i32` from `A` to see a type dependency cycle. Restore the annotation and change `false` to `true` to see a cycle during evaluation.
- In `default.ava`, omit `42` from the first call to make `VALUE` depend on the unfinished default.
- In `buffer.ava`, remove the `usize` suffix from `1024` and inspect the multiplication on the first line.
- In `probe.ava`, change `let x` to `var x`. The compiler can no longer read `x` while calculating `y`.

## Unsafe functions and blocks · Lesson 17

The examples deliberately mark [identity](safety/operations.ava) as unsafe so we can study call permissions before making a system call. Returning an integer unchanged would ordinarily be safe.

| Try this file | What to look for | Result |
|---|---|---:|
| [basic.ava](safety/basic.ava) | An unsafe block supplies the result of `main` | 42 |
| [scope.ava](safety/scope.ava) | Leaving a nested block restores the enclosing permission | 42 |
| [wrapper.ava](safety/wrapper.ava) | An imported alias still requires an explicit block inside an unsafe function | 42 |
| [default.ava](safety/default.ava) | A parameter default has its own scope and supplies a compile-time value | 42 |

```sh
./ava show ast examples/safety/scope.ava
./ava eval examples/safety/wrapper.ava
./ava show ir examples/safety/default.ava
```

In a copy of `scope.ava` in the same directory, change the final expression to `identity(first * 2)`. Run `./ava check` on the copy. The checker points to the call outside the block and to the declaration in `operations.ava`.

## Following a Linux request · Lesson 17

Start with [std/process](../lib/std/process/process.ava). It selects the [Linux x86-64 implementation](../lib/std/os/linux/x86_64/process.ava). The wrappers choose the [request numbers](../lib/std/os/linux/x86_64/numbers.ava) and call the [unsafe intrinsic](../lib/std/os/linux/x86_64/raw.ava). The [error helpers](../lib/std/os/linux/x86_64/errors.ava) interpret the signed result.

All eleven examples pass `ava check`. The interpreter stops only if execution reaches a request. Use `ava build` for those examples and run the resulting executables on Linux x86-64.

| Try this file | What to look for in `show ir` | `ava eval` |
|---|---|---|
| [pid.ava](syscalls/pid.ava) | A safe call to `id` reaches request 39 | Requires native execution |
| [parent-id.ava](syscalls/parent-id.ava) | Only `parent_id` remains alongside `main`. A zero parent ID is valid. | Requires native execution |
| [named.ava](syscalls/named.ava) | The direct request with a named number and the safe wrapper both obtain the same PID | Requires native execution |
| [pid-byte.ava](syscalls/pid-byte.ava) | The PID becomes the return value. The shell sees only the low byte. | Requires native execution |
| [seek.ava](syscalls/seek.ava) | The request number is separate from three words. The result of `twice` is widened to `i64`. | Requires native execution |
| [tuple-result.ava](syscalls/tuple-result.ava) | Lesson 26 returns a triple after a Linux request. Use `show asm` to follow the two uses of `r10`. | Requires native execution |
| [bad-fd.ava](syscalls/bad-fd.ava) | The full signed result is checked against the error range and then against `-EBADF` | Requires native execution |
| [boundary.ava](syscalls/boundary.ava) | Tests both ends of the Linux error range using ordinary comparisons | 42 |
| [early.ava](syscalls/early.ava) | The final argument returns from `main`. The call to `twice` survives and the request disappears. | 42 |
| [discard.ava](syscalls/discard.ava) | Two calls share a single implementation of `id`. | Requires native execution |
| [constant.ava](syscalls/constant.ava) | Only `main` remains after compile-time evaluation. | 42 |
| [guard.ava](syscalls/guard.ava) | The branch skips a request that is still present in the program. | 42 |

```sh
./ava show eval-ir examples/syscalls/constant.ava
./ava show ir examples/syscalls/constant.ava
./ava show ir examples/syscalls/guard.ava
./ava eval examples/syscalls/guard.ava
```

In a copy of `constant.ava`, change `const` to `let`. Find the call to `choose` in the runtime IR. Then change `false` to `true` and compare `ava check` with `ava eval`.

On Linux x86-64, build and run the invalid descriptor example. A status of 42 means the program received the expected raw value of −9.

```sh
./ava build examples/syscalls/bad-fd.ava bad-fd
chmod +x bad-fd
./bad-fd
echo $?
```

Every executable in this group should exit with 42 except `pid-byte`. In a shell with `set -e` disabled, compare its status with the low byte of the child's PID.

```sh
./ava build examples/syscalls/pid-byte.ava pid-byte
chmod +x pid-byte
./pid-byte &
child=$!
wait "$child"
child_status=$?
printf 'PID %s, expected %s, observed %s\n' "$child" "$((child % 256))" "$child_status"
```

Adding 256 to a PID would pass this last test. Lesson 17 shows how to compare the complete PID inside Ava.

## Calling C functions · Lesson 18

Keep the compiler beside its matching `lib` directory. Even the examples with no explicit imports use `lib/core` by default. The commands below start in the repository root. Choose fresh output names if you have already worked through the lesson.

### Declarations and aliases

[providers.ava](intrinsics/providers.ava) uses `builtin` twice in different roles. The compiler supplies the operation named `"bits.pop_count"`. An ordinary Ava function called `builtin` adds 40. The earlier spelling `intrinsic` still works.

```sh
./ava eval examples/intrinsics/providers.ava
./ava show target-ir examples/intrinsics/providers.ava --cpu-features +popcnt
```

The first command prints `42`. In the second listing, look for `pop_count.u8` followed by a call to the ordinary function.

The external declarations below describe functions in [arithmetic.c](ffi/arithmetic.c). You can check each program before compiling the C file. The declarations give Ava enough information to check the arguments and result.

| Try this file | What to look for |
|---|---|
| [main.ava](ffi/main.ava) | The two inputs and result of `add_external` are all `u32`. |
| [scalars.ava](ffi/scalars.ava) | C's `answer(void)` has an empty argument list in Ava. The result of `odd` is a Boolean. |
| [aliases/main.ava](ffi/aliases/main.ava) | [first.ava](ffi/aliases/first.ava) and [second.ava](ffi/aliases/second.ava) give the same C parameters different labels. |
| [aliases/wrapper.ava](ffi/aliases/wrapper.ava) | The Ava wrapper supplies a default and keeps the unsafe call inside a small block. |

```sh
./ava show signatures examples/ffi/scalars.ava
./ava show names examples/ffi/aliases/main.ava
./ava show calls examples/ffi/aliases/main.ava
```

The last command shows two local names for one C symbol.

```text
module 0  7:17  scale_by -> function 1 (C symbol multiply)
module 0  8:17  product -> function 2 (C symbol multiply)
```

Try changing the result type in a copy of the `aliases` directory. Change only `second.ava` from `-> u32` to `-> i32` and run `show signatures` on the copied `main.ava`. The error points to the new result type and a note points to the original declaration in `first.ava`.

### Which calls survive?

Compare [choose.ava](ffi/choose.ava) and [skip.ava](ffi/skip.ava). Both call `choose(false)`. Only the first requires the compiler to calculate the answer.

```sh
./ava eval examples/ffi/choose.ava
./ava eval examples/ffi/skip.ava
./ava show ir examples/ffi/choose.ava
./ava show ir examples/ffi/skip.ava
```

Both runs print `42`. In the first listing only `main` remains. In the second, look inside `choose` for `call.c.u32`. The interpreter skips that branch, but the generated program still needs a definition of `add_external`.

`ava run` reports `external call requires native execution` if it reaches a C call. You can build [early.ava](ffi/early.ava) and [choose.ava](ffi/choose.ava) without a C object file because no external calls remain in their runtime IR.

| Try this file | What to look for |
|---|---|
| [bodies.ava](ffi/bodies.ava) | Compare `show eval-ir` with `show ir`. The compiler evaluates `twice(10)` and leaves the call to `add_external`. |
| [order.ava](ffi/order.ava) | In `show ir`, the two calls to `twice` produce 8 and 50 in that order. The call to `subtract` passes 50 first. |
| [early.ava](ffi/early.ava) | The first call to `twice` remains. Evaluating the next argument returns 42 from `main` before the subtraction. |
| [discard.ava](ffi/discard.ava) | Discarding the result still leaves a call. Try `run` to see where the interpreter stops. |
| [count.ava](ffi/count.ava) | Only the compiler builtin can become a POPCNT instruction. The C symbol named `pop_count` still requires a call. |
| [combine.ava](ffi/combine.ava) | The arguments are written in reverse order. The C function weights them by position, so passing them in the wrong order changes the answer. |

```sh
./ava show target-ir examples/ffi/count.ava --cpu-features +popcnt
./ava show ir examples/ffi/combine.ava
```

Look for `pop_count.u8` and `call.c.u8` in the first listing. In the second, `%0` holds 4 and `%3` holds 1. The call puts the values in parameter order, giving the C function everything it needs to calculate 1 + 4 + 9 + 16 = 30.

```text
%4 = call.c.u32 @f0.combine(%3, %2, %1, %0)
```

### Following a call into machine code

Use `show mir` and `show asm` to inspect the arguments, then let Ava write the object file directly. Use fresh output names when repeating these commands. Clang compiles the C helper and LLD links the two Linux x86-64 objects. You can build and inspect them on macOS with these LLVM tools. Run the executables on Linux x86-64.

```sh
./ava show mir examples/ffi/eight.ava
./ava show asm examples/ffi/eight.ava > caller.s
./ava emit obj examples/ffi/eight.ava caller.o
clang --target=x86_64-linux-gnu -ffreestanding -O2 -c examples/ffi/eight.c -o eight.o
ld.lld -m elf_x86_64 --fatal-warnings -e _start caller.o eight.o -o eight
```

In `caller.s`, look for the last two argument transfers before the call. Ava evaluates `h` first and stores it at `[rbp - 56]`. The C function expects `g` in the first outgoing slot.

```asm
mov rax, QWORD PTR [rbp - 64]
mov QWORD PTR [rsp], rax
mov rax, QWORD PTR [rbp - 56]
mov QWORD PTR [rsp + 8], rax
call calculate@PLT
```

On Linux x86-64, run `./eight` followed by `echo $?`. The expected status is `78`. Swapping the two values would give `87`.

For each program below, repeat the commands with the indicated source and helper. For [clobber.s](ffi/clobber.s), use `clang --target=x86_64-linux-gnu -c examples/ffi/clobber.s -o clobber.o` and link `caller.o` with `clobber.o`.

| Ava source | Helper | What to inspect | Exit status |
|---|---|---|---:|
| [combine.ava](ffi/combine.ava) | [arithmetic.c](ffi/arithmetic.c) | The fourth integer travels in `rcx`. | 30 |
| [eight.ava](ffi/eight.ava) | [eight.c](ffi/eight.c) | Two arguments travel on the stack. | 78 |
| [scalars.ava](ffi/scalars.ava) | [arithmetic.c](ffi/arithmetic.c) | `movzx eax, al` reads the Boolean returned by `odd(256)`. | 42 |
| [width.ava](ffi/width.ava) | [arithmetic.c](ffi/arithmetic.c) | The same byte means −2 as `i8` and 254 as `u8`. An integer flag of 256 is nonzero. | 42 |
| [live.ava](ffi/live.ava) | [clobber.s](ffi/clobber.s) | The value 19 survives a call that changes every caller-saved integer register. | 42 |
| [two.ava](ffi/two.ava) | [clobber.s](ffi/clobber.s) | The first result survives the second call in `[rbp - 8]`. | 46 |
| [trace.ava](ffi/trace.ava) | [clobber.s](ffi/clobber.s) | Both calls have return-address records. Only `divide` is still active when the division occurs. | 42 |

In a copy of `trace.ava`, change `other - 22` to `other - 23` and rebuild. The resulting division by zero should produce a caller note for `divide`. The earlier call to `clobber` has already returned.

### Two calls, one symbol

Compare [aliases/main.ava](ffi/aliases/main.ava) with [aliases/divide.ava](ffi/aliases/divide.ava). Both call `multiply` twice through different declarations. Dividing the sum by one keeps the answer at 42 and adds references to diagnostic data.

```sh
./ava show bytes examples/ffi/aliases/main.ava
./ava emit obj examples/ffi/aliases/main.ava aliases.o
./ava emit obj examples/ffi/aliases/divide.ava divide.o
llvm-readelf -rs aliases.o divide.o
```

Find the two `R_X86_64_PLT32` records at offsets `0x3b` and `0x68`. They share one undefined `multiply` symbol. In `divide.o`, the local `.rodata` symbol moves `multiply` from index 3 to 4. The two additional `R_X86_64_PC32` records refer to the error message and the call table.

Why does the call table have a different addend from the one in Section 17? The path `examples/ffi/aliases/divide.ava` adds 13 bytes to the diagnostic compared with `aliases/divide.ava`. The table follows that message, so its addend increases from `0x31` to `0x3e`. The two call sites stay in place.

### Replacing the C implementation

Compile [main.ava](ffi/main.ava) once. In the byte listing, look for the unresolved call to `add_external`. A flat binary cannot carry that relocation, so use `emit obj`. Ava supplies `_start`. The Lesson 18 linker accepts only one input.

For the small object we carry into Lesson 19, save just the header and the first function from [arithmetic.c](ffi/arithmetic.c) as `arithmetic.c` in the repository root. Leave the longer file in `examples/ffi` intact. It supplies the other examples as well.

```c
#include <stdint.h>

uint32_t add_external(uint32_t left, uint32_t right) {
    return left + right;
}
```

```sh
./ava show bytes examples/ffi/main.ava
./ava emit obj examples/ffi/main.ava main.o
clang --target=x86_64-linux-gnu -O2 -ffreestanding -c arithmetic.c -o arithmetic.o
ld.lld -m elf_x86_64 --fatal-warnings -e _start main.o arithmetic.o -o reference
llvm-objdump -d -M intel reference
```

Follow the call to `add_external` in the disassembly. Now link the same `main.o` with [changed.c](ffi/changed.c), which adds one to the sum. Each executable needs exactly one definition of `add_external`.

```sh
clang --target=x86_64-linux-gnu -O2 -ffreestanding -c examples/ffi/changed.c -o changed.o
ld.lld -m elf_x86_64 --fatal-warnings -e _start main.o changed.o -o changed
```

On Linux x86-64 the three exit statuses should be `42`, `43` and `42`.

```sh
./reference
echo $?
./changed
echo $?
./reference
echo $?
```

### Checking the encoder against Clang

Assemble the same caller separately and compare just the instructions. The complete objects can differ in symbol types and section layout.

```sh
./ava show asm examples/ffi/main.ava > main.s
clang --target=x86_64-linux-gnu -c main.s -o assembled.o
llvm-objcopy -O binary --only-section=.text main.o main.text
llvm-objcopy -O binary --only-section=.text assembled.o assembled.text
cmp main.text assembled.text
echo $?
```

For this caller, `cmp` should print nothing and return `0`. Does matching code also guarantee matching stack permissions? Link the assembled caller and check both program headers.

```sh
ld.lld -m elf_x86_64 --fatal-warnings -e _start assembled.o arithmetic.o -o via-assembly
llvm-readelf -lW reference via-assembly | grep GNU_STACK
```

Both lines should show `RW`. The assembler learns that the stack needs no execute permission from the `.note.GNU-stack` directive in `main.s`. Ava writes that section directly into `main.o`. Keep `main.o`, `arithmetic.o` and `reference` for Lesson 19.

## Linking several object files · Lesson 19

Ava now links multiple objects into a static Linux x86-64 executable. Choose fresh output names because Ava refuses to overwrite an existing file.

If you kept `main.o`, `arithmetic.o` and `reference` from Lesson 18, skip this first block. Otherwise start in the repository root with the one-call [main.ava](ffi/main.ava) and the short [arithmetic.c](linking/arithmetic.c).

```sh
./ava emit obj examples/ffi/main.ava main.o
clang --target=x86_64-linux-gnu -O2 -ffreestanding -c examples/linking/arithmetic.c -o arithmetic.o
ld.lld -m elf_x86_64 --fatal-warnings -e _start main.o arithmetic.o -o reference
```

Give Ava the same two inputs.

```sh
./ava link main.o arithmetic.o app
llvm-objdump -d -M intel reference app
```

Find the call to `add_external` in each executable. The linkers can choose different addresses. On Linux x86-64 both programs should return `42`.

```sh
chmod +x app
./reference
echo $?
./app
echo $?
```

### Which file defines the function?

Use a fresh directory to keep the original pair intact. [main.ava](linking/main.ava) calls `add_external` twice. In [helper.c](linking/helper.c) a private function called `local` adds one to the sum. In [adjust.c](linking/adjust.c) a different `local` subtracts one. Keep the calls visible by disabling tail-call optimisation.

```sh
mkdir symbols
cd symbols
cp ../examples/linking/main.ava .
../ava emit obj main.ava main.o
clang --target=x86_64-linux-gnu -ffreestanding -O2 -fno-optimize-sibling-calls -c ../examples/linking/helper.c -o helper.o
clang --target=x86_64-linux-gnu -ffreestanding -O2 -fno-optimize-sibling-calls -c ../examples/linking/adjust.c -o adjust.o
llvm-readelf -rs main.o helper.o adjust.o
../ava link main.o helper.o adjust.o chain
../ava link adjust.o helper.o main.o chain-reversed
llvm-readelf -Ws chain
llvm-objdump -d -M intel chain
```

Both orders should return `42` on Linux x86-64. In `chain`, look for two local symbols named `local` at different addresses. Follow the symbol index of each call through its own file's symbol table. Try removing the division by one in a separate copy of `main.ava`. It changes the index of `add_external`. The two calls still refer to the same function. Keep the original `main.ava` and `main.o` for the remaining examples.

### What counts as a definition?

[private.c](linking/private.c) keeps a local definition of `adjust` in the object. [unused.s](linking/unused.s) declares a global name without referring to it in a relocation.

```sh
clang --target=x86_64-linux-gnu -ffreestanding -O2 -c ../examples/linking/private.c -o private.o
clang --target=x86_64-linux-gnu -c ../examples/linking/unused.s -o unused.o
llvm-readelf -rs private.o unused.o
cp adjust.o another.o
```

Try these commands separately from the same directory.

| Command | Expected result |
|---|---|
| `../ava link main.o helper.o private.o missing-adjust` | The local `adjust` cannot satisfy the reference in `helper.o`. |
| `../ava link main.o helper.o private.o another.o resolved` | The global `adjust` in `another.o` resolves the call. |
| `../ava link main.o helper.o adjust.o another.o duplicate` | Two global definitions of `adjust`. The diagnostic names both files. |
| `../ava link main.o helper.o adjust.o unused.o unused-name` | Symbols resolve because no relocation needs `never_called`. |
| `../ava link helper.o adjust.o missing-entry` | Missing `_start`. |

For an independent check, link the three original objects with LLD. Run the resulting executable on Linux x86-64. The exit status should be `42`.

```sh
ld.lld -m elf_x86_64 --fatal-warnings -e _start main.o helper.o adjust.o -o reference
./reference
echo $?
cd ..
```

### Where do the instructions begin?

Return to the `symbols` directory from the previous example. Increase the alignment of the helper's code without changing its instructions.

```sh
cd symbols
llvm-objcopy --set-section-alignment .text=64 helper.o aligned.o
../ava link main.o aligned.o adjust.o aligned
llvm-readelf -lW aligned
```

With the lesson's 329, 36 and 20 bytes of code, the three contributions begin at offsets 0, 384 and 432. The RX segment now occupies 452 bytes. Compiler versions can change these sizes.

### Which bytes must come from the file?

Keep `main.o`. Each of the following C files supplies its own `add_external`, so link just one at a time. The last column gives the exit status when linked with Ava and run on Linux x86-64.

| C source | What to inspect | RW file / memory bytes | Exit |
|---|---|---:|---:|
| [table.c](linking/table.c) | Four read-only integers and a reference to their address | No RW load | 42 |
| [automatic.c](linking/automatic.c) | A fresh counter on each call | No RW load | 41 |
| [data.c](linking/data.c) | A shared counter starting at 40 | 4 / 4 | 42 |
| [bss.c](linking/bss.c) | A shared counter starting at zero | 0 / 4 | 42 |
| [mixed.c](linking/mixed.c) | Initialised and zero-filled storage in one load | 4 / 8 | 42 |
| [large.c](linking/large.c) | A one-mebibyte array | 0 / 1,048,576 | 42 |

```sh
for src in table automatic data bss mixed large seed; do
    clang --target=x86_64-linux-gnu -O2 -ffreestanding -fpie -c "../examples/linking/$src.c" -o "$src.o"
done
clang --target=x86_64-linux-gnu -O0 -ffreestanding -fpie -c ../examples/linking/table.c -o table0.o
llvm-readelf -SWr table0.o table.o
llvm-readelf -SW mixed.o
for name in table table0 automatic data bss mixed large; do
    ../ava link main.o "$name.o" "$name"
done
../ava link mixed.o main.o mixed-reversed
llvm-readelf -lW mixed mixed-reversed
```

With Clang 22.1.5, the two input orders put `_start` at `0x401000` and `0x401030`. The 33 bytes of C code in the second plan need 15 bytes of padding before Ava's code. Compare the entry address with the start of the RX segment in LLD's executable. LLD may choose a different image base.

```sh
ld.lld -m elf_x86_64 -z separate-code --fatal-warnings -e _start mixed.o main.o -o reverse
llvm-readelf -lWs reverse
```

Try two changes independently. First, give the zero-filled counter in `mixed.o` a 16-byte alignment. Then shrink the array in `large.c` to 64 bytes and link it alongside the four-byte variable from [seed.c](linking/seed.c).

```sh
llvm-objcopy --set-section-alignment .bss=16 mixed.o aligned-bss.o
../ava link main.o aligned-bss.o aligned-bss
clang --target=x86_64-linux-gnu -O2 -ffreestanding -fpie -DCAPACITY=64 -c ../examples/linking/large.c -o small.o
../ava link main.o small.o seed.o small-first
../ava link main.o seed.o small.o seed-first
llvm-readelf -lW aligned-bss small-first seed-first
cd ..
```

The aligned counter needs 4 file bytes and 20 memory bytes. With 16-byte array alignment, either order of `small.o` and `seed.o` needs 4 file bytes and 80 memory bytes. The padding belongs to the zero-filled part of the segment.

Why might the RX sizes differ by one byte? Inspect `llvm-readelf -SW seed.o` inside `symbols`. Clang 22.1.5 emitted an empty `.text` section with four-byte alignment. Placing it last rounds 363 bytes of code up to 364. Placing it before `small.o` lets the next section's alignment absorb the padding.

### How many bytes does a relocation change?

Return to `symbols`. [store.c](linking/store.c) reads a variable and writes 42 to it. Inspect the two displacements. Clang emits addends of −4 and −8 because the store has another four bytes after the displacement. Each relocation changes only four bytes.

```sh
cd symbols
clang --target=x86_64-linux-gnu -O2 -ffreestanding -fpie -c ../examples/linking/store.c -o store.o
llvm-objdump -dr -M intel store.o
../ava link main.o store.o store
llvm-objdump -d -M intel store
```

Try four ways of reading the same table. Keep `table.o` from the earlier example. Compile [address.c](linking/address.c) and [read.c](linking/read.c) separately so that the table address crosses a C function boundary. [full.s](linking/full.s) explicitly reserves eight bytes for that address.

```sh
for name in table address read; do
    clang --target=x86_64-linux-gnu -O2 -ffreestanding -fno-pic -fno-pie -c "../examples/linking/$name.c" -o "fixed-$name.o"
done
clang --target=x86_64-linux-gnu -c ../examples/linking/full.s -o full.o
llvm-readelf -rW table.o fixed-table.o fixed-address.o full.o
../ava link main.o fixed-table.o fixed
../ava link main.o fixed-address.o fixed-read.o address
../ava link main.o full.o full
```

| Input | Table reference with Clang 22.1.5 |
|---|---|
| `table.o` | `R_X86_64_PC32` uses a relative displacement. |
| `fixed-table.o` | `R_X86_64_32S` requires the address to survive sign extension. |
| `fixed-address.o` | `R_X86_64_32` requires the address to survive zero extension. |
| `full.o` | `R_X86_64_64` stores the full address. |

### Can a pointer refer to zero-filled storage?

In [pointer.c](linking/pointer.c), `slot` holds the address of an integer initialised to 40. In [zero-pointer.c](linking/zero-pointer.c), it points into `.bss`. In both cases the linker must write the pointer into `.data`.

```sh
for name in pointer zero-pointer; do
    clang --target=x86_64-linux-gnu -O2 -ffreestanding -fpie -c "../examples/linking/$name.c" -o "$name.o"
    ../ava link main.o "$name.o" "$name"
done
../ava link main.o seed.o pointer.o seeded
llvm-readelf -rW pointer.o zero-pointer.o
llvm-readelf -sW -x .data seeded
llvm-objdump -d -M intel seeded
```

Read the eight bytes at `slot` in little-endian order and compare the result with the address of `id`. Both `seed` and `id` start at 40. To tell them apart, change `seed` to 100 in a copy of [seed.c](linking/seed.c), recompile that copy and relink under a fresh name. The program should still return 42. Following a pointer to `seed` by mistake would give 102.

On Linux x86-64, each of these programs should return 42 except `automatic`, which returns 41.

```sh
for name in chain chain-reversed automatic data bss mixed table table0 large store fixed address full pointer zero-pointer seeded; do
    chmod +x "$name"
    "./$name"
    echo "$name returned $?"
done
cd ..
```

### Does the order of the objects affect a diagnostic?

Return to `symbols` with `helper.o` and `adjust.o` from the earlier example. In [failure.ava](linking/failure.ava), the two C calls produce 21 and 42. The division in Ava then fails. Move the caller between the C objects and check that the error still points at the division.

```sh
cd symbols
cp ../examples/linking/failure.ava .
../ava emit obj failure.ava failure.o
../ava link failure.o helper.o adjust.o failure-first
../ava link helper.o failure.o adjust.o failure-middle
```

Both programs should print `failure.ava:7:12: runtime error: zero divisor` and exit with status 1 on Linux x86-64. The address of the instruction changes. Its location in the source stays the same.

### Which references need a Global Offset Table?

Keep working in `symbols`. Compile [table.c](linking/table.c) and [mixed.c](linking/mixed.c) with the same flags. Compare the relocations that Clang chose for a private table and two global counters.

```sh
for name in table mixed; do
    clang --target=x86_64-linux-gnu -O2 -fPIC -c "../examples/linking/$name.c" -o "pic-$name.o"
    ../ava link main.o "pic-$name.o" "pic-$name"
done
llvm-readelf -rW pic-table.o pic-mixed.o
llvm-readelf -SWl pic-table pic-mixed
llvm-readelf -x .got pic-mixed
```

With Clang 22.1.5, only `pic-mixed` needs a `.got`. Its two eight-byte entries hold the addresses of `id` and `calls`. The entries stay read-only as the counters change.

Now compile [helper.c](linking/helper.c) with `-fno-plt`. Compare the call to `adjust` with the one in `helper.o`. Then try [twice.c](linking/twice.c), which calls `adjust` twice.

```sh
clang --target=x86_64-linux-gnu -O2 -ffreestanding -fPIE -fno-optimize-sibling-calls -fno-plt -c ../examples/linking/helper.c -o indirect.o
llvm-objdump -dr -M intel helper.o indirect.o
../ava link main.o indirect.o adjust.o via-slot
for opt in 0 2; do
    clang --target=x86_64-linux-gnu -O"$opt" -ffreestanding -fPIE -fno-plt -c ../examples/linking/twice.c -o "twice$opt.o"
    ../ava link main.o "twice$opt.o" adjust.o "twice$opt"
done
llvm-objdump -dr -M intel twice0.o twice2.o
llvm-readelf -x .got via-slot twice0 twice2
```

Look for two memory operands at `-O0` and one load into `r14` at `-O2`. Both versions need just one slot for `adjust`. Omitting `adjust.o` from the `via-slot` link should produce an undefined symbol error naming `indirect.o`.

### Can two objects share one slot?

In Appendix V, [second-ref.s](linking/second-ref.s) adds another reference to `adjust`. Stay in `symbols` and compare the symbol indices in the two relocation records.

```sh
clang --target=x86_64-linux-gnu -c ../examples/linking/second-ref.s -o second-ref.o
llvm-readelf -rW indirect.o second-ref.o
../ava link main.o indirect.o second-ref.o adjust.o shared-slot
llvm-readelf -x .got shared-slot
llvm-readelf -sW shared-slot | grep ' adjust$'
```

Both references resolve to the same definition. Expect exactly eight bytes in `.got`. Read them in little-endian order and compare the address with the value of `adjust`. A program with two identical slots would also return 42, so the exit status alone cannot tell us whether the linker shared the slot.

### Can we skip the intermediate Ava object?

Give `build` the Ava source first, any additional objects in order and the output path last. Keep the same spelling of the source path used to generate `main.o` so the embedded diagnostics match.

```sh
../ava build main.ava indirect.o adjust.o built
cmp built via-slot
echo $?
../ava build ../examples/linking/counter.ava data.o counter
```

Expect `cmp` to print nothing and `echo` to print 0. Repeating the build with the same destination should fail and leave `built` unchanged.

In [counter.ava](linking/counter.ava), the first call discards its result. The second call sees the increment in [data.c](linking/data.c). On Linux x86-64 every program below should return 42, including both runs of `counter`.

```sh
for name in pic-table pic-mixed via-slot twice0 twice2 shared-slot built counter counter; do
    chmod +x "$name"
    "./$name"
    echo "$name returned $?"
done
cd ..
```

## Returning unit · Lesson 20

The [unit examples](unit/README.md) follow a call from Ava source through the interpreter to native code. In Section 8 use `./ava show calls examples/unit/answer.ava`. By Section 13, try `./ava show eval-ir examples/unit/select.ava --no-prelude` to see how four parameters define just two numbered inputs. In Section 19, use `./ava show asm examples/unit/live.ava --no-prelude` to see how the caller preserves 42 across a call that returns unit.

In Section 16, try [overridden-default.ava](unit/overridden-default.ava) to see when the compiler evaluates a default. For the stack experiment in Appendix M, compare [padding.ava](unit/padding.ava) and [nested-arguments.ava](unit/nested-arguments.ava).

In Sections 20–22, try the [C examples](unit/README.md#calling-c--sections-2022). Compare the two writes in `check-both.ava` with the same operations in reverse order.

## Calling Ava from C · Lesson 21

The [C export examples](exports/README.md) start with a C caller looking for `answer`. Compare the runtime IR of the same Ava file with and without `--as-library`, then follow a public alias and a private helper through a folder import.

Link the same C caller with two different libraries. Then try [passing narrow arguments](exports/parameters/narrow.ava) and [calling back into C from a loop](exports/observer/loop.ava). The observer shows how often a call ran even when it returned no value.

Finish Lesson 21 by following [a trace across a C call](exports/trace/sample.ava), [a failure on a worker thread](exports/trace/worker.c) and [one library shared by C and Ava](exports/boundary/math.ava). The [walkthrough](exports/README.md) includes the expected diagnostics and exit statuses.

## Compiling Ava libraries · Lesson 22

Start with [a call through the source](ava-libraries/distinct.ava). Then check [the same calculation through a handwritten interface](ava-libraries/client/main.ava). The [walkthrough](ava-libraries/README.md) shows how two public names share one implementation and where the caller finds the missing arguments.

Link [an independent client](ava-libraries/independent/main.ava) with the compiled library. Compare [two calls to one export](ava-libraries/client/names.ava) with [two calls to different exports](ava-libraries/client/both.ava). Finally, try [two libraries that both define `add`](ava-libraries/addition/main.ava).

Generate a library interface with [private expressions as defaults](ava-libraries/defaults/math.ava). Then [rename the interface and object](ava-libraries/README.md#can-we-rename-both-files) and follow the call through a different library root.

Compare [forwarding a declaration](ava-libraries/forwarding/math.ava) with [writing a wrapper](ava-libraries/forwarding/wrapper.ava). The [distribution walkthrough](ava-libraries/README.md#which-library-supplies-a-re-export) shows which files the client needs and how to identify the requested function in each object.

[Replace a library](ava-libraries/versions/README.md) while keeping the original client object. Compare [a change in argument order](ava-libraries/versions/roles/second.ava) with [a change in a default](ava-libraries/versions/offset/revised.ava), then [evaluate one function from source and link another](ava-libraries/versions/mixed/main.ava).

## Passing a function to another function · Lesson 23

Start with [the type of an operation](function-types/apply.ava). Use [the call listings](function-types/README.md#what-determines-the-destination) to follow shadowing, a returned function, reassignment and defaults. Compare [two selectors](function-types/README.md#who-receives-scale) and [a mutable provider](function-types/context.ava) to see which call supplies the context and when it is read. Then [follow a parameter across files](function-types/roles/main.ava) and [compare unsafe and builtin functions](function-types/README.md#which-operations-can-we-pass).

Run the [evaluation order examples](function-types/README.md#when-is-the-destination-chosen) and [follow the interpreter frames](function-types/README.md#which-frame-receives-the-result). Compare [calculating a result with selecting a function](function-types/README.md#which-bodies-survive-compilation), then [inspect the target IR with POPCNT enabled](function-types/README.md#does-popcnt-remove-the-function).

[Call two saved addresses](function-types/address/compose.ava), [compare the relocations for a saved value and a constant](function-types/README.md#which-instruction-needs-a-relocation), then [follow a failing callback across an object boundary](function-types/README.md#how-far-can-the-trace-go).

[Pass a private callback into a library](function-types/libraries/apply/main.ava), [return a function that needs a context](function-types/libraries/returns/main.ava) and [relink an existing client after changing a default](function-types/libraries/README.md#which-object-supplies-the-default).

[Pass a private Ava function to C](function-types/callbacks/README.md), [trace a missing callback](function-types/callbacks/required/exercise.ava) and [compare local, library and C calls](function-types/callbacks/README.md#one-calculation-three-arrangements).

## Writing a function where we need it · Lesson 24

Replace [a named function](function-types/apply.ava) with [a function literal](anonymous-functions/literal.ava), then [pass two different operations](anonymous-functions/two.ava) through the same call site. The [walkthrough](anonymous-functions/README.md) follows a returned function, explains which declarations its body can use and shows how an argument can change the next call.

Try [leaving out both annotations](anonymous-functions/inferred.ava) when the caller knows the signature. Then [move an early return](anonymous-functions/order.ava) and compare the two byte additions with [a sum bound to a local](anonymous-functions/independent.ava).

[Select a function using a local constant](anonymous-functions/select.ava), [supply a contextual argument at the call](anonymous-functions/scale.ava) and [compare three ways to schedule the same multiplication](anonymous-functions/README.md#when-does-the-multiplication-run).

[Follow two saved addresses](anonymous-functions/compose.ava), [pass a private callback to C](anonymous-functions/c/main.ava) and [call two private functions across an Ava library boundary](anonymous-functions/library/main.ava). The [build instructions](anonymous-functions/README.md#which-object-supplies-the-address) keep generated interfaces in a temporary directory.

[Relink a client after changing or removing its default callback](anonymous-functions/README.md#who-chooses-the-default). Compare [direct and indirect calls](anonymous-functions/README.md#does-a-direct-call-save-work) in Appendix W, then [reconstruct an integer from its quotient and remainder](anonymous-functions/decimal.ava).

## Keeping two values together · Lesson 25

Keep the [quotient and remainder](tuples/parts.ava) in one tuple, [select a nested field](tuples/select.ava) and [call a function stored beside its argument](tuples/job.ava). Follow the [tuple walkthrough](tuples/README.md) to run the examples, trace a pair through two branches and compare the same call at compile time and at runtime.

[Update a nested field](tuples/compound.ava), [unpack a tuple](tuples/unpack.ava) and [advance two Fibonacci numbers together](tuples/fibonacci.ava). In [the comparison experiment](tuples/order.ava), find out why both assignments execute even though the first fields differ.

[Count stack slots](tuples/frame.ava), [follow a pair through either branch](tuples/score.ava) and [exchange the digits while keeping a copy](tuples/decimal.ava). Would getting 43 back prove that the quotient and remainder are correct? Try [two different ways to get the wrong pair](tuples/remainder.ava), then [count how many wrong pairs still reconstruct the dividend](tuples/count.ava).

## Passing and returning composite values · Lesson 26

[Return a quotient and remainder](tuple-calls/decimal.ava), [save two results](tuple-calls/twice.ava) and [pass a pair through a callback](tuple-calls/callback.ava). The [walkthrough](tuple-calls/README.md) follows a pair between interpreter frames and compares evaluation IR with runtime IR.

[Trace a recursive call](tuple-calls/recursive.ava), [supply a contextual pair](tuple-calls/with.ava) and [save a tuple in a module constant](tuple-calls/constant.ava). Compare [make.ava](tuple-calls/make.ava) with [answer.ava](tuple-calls/answer.ava). Both return 62. Which one still needs a tuple at runtime?

[Follow a pair through two registers](tuple-calls/saved-results.ava) and [pass a pair across the register boundary](tuple-calls/split.ava). In [mark.ava](tuple-calls/mark.ava), an argument takes no space but changes a later argument. The [native walkthrough](tuple-calls/README.md#can-we-return-a-pair-in-two-registers) shows where to find each word.

[Return a triple through a nested call](tuple-calls/wide.ava), [save an argument before another argument changes it](tuple-calls/snapshot.ava) and [pass a triple on the stack](tuple-calls/wide-stack.ava). In the [walkthrough](tuple-calls/README.md#who-provides-space-for-a-third-result-word), trace two addresses through the same call and check the transfer bytes at the signed displacement boundary.

[Compile a tuple library](tuple-calls/libraries/README.md), change a [callback default](tuple-calls/libraries/jobs/replacement.ava) and relink an existing client. Then [pass a pair between three object files](tuple-calls/libraries/division/main.ava). Can a [wrong pair still give 43](tuple-calls/libraries/README.md#can-a-wrong-pair-still-give-43)? [Check both fields](tuple-calls/verify.ava) over 65,280 divisions and see [what can change behind an identical interface](tuple-calls/libraries/README.md#what-can-change-behind-an-identical-interface).

## Structures and methods · Lesson 27

Why can we count a [time interval](structures/meaning.ava) as 42 bytes? Give the two concepts [distinct types](structures/span.ava). Follow the [walkthrough](structures/README.md) to inspect [field offsets](structures/layout.ava), compare [tuple](structures/width.ava) and [structure](structures/ir/span.ava) code, and pass a [saved callback](structures/calls/job.ava) through a nested structure.

[Update a nested endpoint](structures/updates/nested.ava) while replacing the entire row. [Omit a field or explicitly supply zero](structures/defaults/price/main.ava), then [copy a default span and callback](structures/defaults/job.ava). Compare `show eval-ir` and `show ir` to see when the default becomes a value.

[Chain methods](structures/methods/receiver/chain.ava), [save a receiver before an argument changes it](structures/methods/receiver/order.ava) and [call `max` on an integer variable](structures/methods/primitive/receivers.ava). [Compile a span library](structures/README.md#what-crosses-a-library-boundary) and [relink a client after changing field order or defaults](structures/README.md#which-changes-require-a-new-client).

Why does [a client that uses only the defaults](structures/libraries/contracts/constant-only.ava) still work after the fields trade places? Then [compare two implementations of `prefix`](structures/README.md#which-30-bytes-did-we-keep). Both return 30 bytes. Only one keeps the first byte.

## Generic functions and traits · Lesson 28

[Choose between two values](generics/choose.ava), [select a span and a predicate](generics/spans.ava) and [supply type arguments by name](generics/ordered.ava). The [walkthrough](generics/README.md) shows why three calls can share two implementations.

[Swap two types on each recursive call](generics/phases.ava). One call in `main` becomes a constant. Why does the executable still need both specialisations?

[Infer a callback's integer width](generics/inference/widths.ava), [combine defaults with contextual arguments](generics/inference/context.ava) and [save a generic function as a concrete value](generics/references/saved.ava). The [inference examples](generics/README.md#which-argument-determines-the-type) show when a result annotation changes arithmetic.

[Choose a method through a trait bound](generics/traits/bounds.ava) and [follow a default across modules](generics/traits/ownership/main.ava). The [trait walkthrough](generics/traits/README.md) compares fields, inherent methods and trait methods.

[Compare spans by length or by endpoints](generics/equality/span.ava), [derive equality for a nested structure](generics/derive/nested.ava) and [measure a packet](generics/layout/packet.ava). The [walkthrough](generics/README.md#which-equality-does-the-operator-use) shows why moving one Boolean saves four bytes.

[Follow two imports to one specialisation](generics/distribution/source/main.ava), then [link the same client against three providers](generics/README.md#what-must-a-library-client-receive). In [scores.ava](generics/scores.ava), compare two spans by their endpoints, lengths and scores. [Inspect the calls](generics/README.md#when-does-the-last-scoring-body-disappear) to see which ones survive compilation.

## Generic structures, enums and pattern matching · Lesson 29

[Start with two competitions](generic-data/entries.ava), then [compare the layouts of generic entries](generic-data/layout/entries.ava). See how [a later field determines an earlier callback's type](generic-data/inference/callback.ava) and [a single field default produces two sizes](generic-data/defaults/rounds.ava). The [walkthrough](generic-data/README.md) includes the expected results and small changes to try.

[Map a span to its length](generic-data/members/members.ava), [let a function win a round](generic-data/conditional/callback.ava) and [compare the two rounds](generic-data/conditional/checkpoint.ava). The [equality examples](generic-data/README.md#when-does-an-entry-need-equality) show when an implementation needs a bound on its item.

[Run the competition](generic-data/contest/main.ava) using [a generic decision and a verdict with metadata](generic-data/contest/rules.ava). Explore [guards](generic-data/matches/guard.ava), [computed patterns](generic-data/calculations/masks.ava), [range coverage](generic-data/intervals/exercise.ava) and [conditional equality](generic-data/comparisons/callback.ava). The [example guide](generic-data/README.md#enums-and-pattern-matching) follows the winning entry through the interpreter and the native calling convention.

[Build the rules as a separate library](generic-data/README.md#compiling-the-library-separately). Follow [field defaults calculated by the client](generic-data/formulas/plan.ava), [a changed HTTP status](generic-data/compatibility/http.ava) and [two interfaces for the same competition](generic-data/contest/both.ava).

## Option and Result · Lesson 30

[Decode two digits](outcomes/decoder.ava), [preserve two different arithmetic errors](outcomes/arithmetic.ava) and [discard a result deliberately](outcomes/discard/explicit.ava). The [walkthrough](outcomes/README.md) compares a match with an eager argument, follows an alias back to core and shows where a generic discard fails.

[Distinguish read and write errors](outcomes/constructors/copy.ava) with constructor callbacks, [choose the first present value](outcomes/fallback/chain.ava) with `??` and [recover from a failed read](outcomes/recovery/recover.ava) with `catch`. Try [both operators together](outcomes/recovery/nested.ava) to distinguish a missing count from a read error.

[Propagate the first bad digit](outcomes/propagation/decoder.ava) with `?`, [convert two error types](outcomes/propagation/divide.ava) and [return from an anonymous function](outcomes/boundaries/callback.ava). The [outcome guide](outcomes/README.md#which-function-returns) follows propagation through constant evaluation, [a failed guard](outcomes/verification/guard.ava) and [a larger return value](outcomes/verification/transport.ava).

[Pass a result between independent libraries](outcomes/README.md#which-library-owns-option) and inspect the method compiled into the client. Then [read a two-digit record](outcomes/records/reader.ava) and [check every valid pair](outcomes/records/property.ava). The [record examples](outcomes/README.md#when-should-we-read-the-second-digit) distinguish clean end, incomplete input and failure.

## Testing and benchmarking · Lesson 31

Start with [one decoder](benchmarks/digits.ava). Run it as an application, select its four tests, measure the round trip or [link a separate client](benchmarks/README.md#what-does-a-library-client-see). See [how a test passes its runner across modules](testing/README.md#how-does-a-helper-get-the-runner) when a helper uses another parameter name.

[Reverse two decimal digits](testing/decimal.ava) and see why checking the sum can miss 90 wrong answers. [Keep functions called test and bench](testing/names.ava) and inspect their IR. The [discovery guide](testing/README.md) compares selecting a file, a directory and an exact label across two modules.

[Run a suite without entering main](testing/entries/suite.ava), [continue after a zero divisor](testing/recovery/recovery.ava) and [check the evaluation order of named arguments](testing/evidence/once.ava). The [runner guide](testing/README.md#running-tests) identifies the deliberately failing examples. [Test error propagation](testing/outcomes/client.ava), [follow an assertion through an anonymous function](testing/outcomes/callback.ava) and [detect a read that should never occur](testing/outcomes/reads.ava).

[Check every pair of bytes](testing/properties/pairs.ava), [replay a counterexample](testing/properties/replay.ava) and [reduce a failing division to one divided by one](testing/properties/README.md). The faulty implementation passes 8,192 reconstruction checks. Which part of the specification did we leave out?

[Run native benchmarks](benchmarks/README.md), compare [compile-time](benchmarks/inspection/folded.ava) and [runtime](benchmarks/inspection/runtime.ava) calls, then [reset the input for every batch](benchmarks/sequence.ava). Compare automatic calibration with [a fixed batch](benchmarks/settings/fixed.ava) and [a single sample without warmup](benchmarks/settings/reset.ava). Use `--raw` to inspect the measured batches in execution order.

## Fixed-size arrays · Lesson 32

[Read a row](arrays/shapes.ava) using either bracket spelling, [count initialiser evaluations](arrays/initialisers.ava) and [save a row across a swap](arrays/swap.ava). The [array guide](arrays/README.md) follows a constant callback into runtime IR and shows why a second loop iteration can expose a faulty copy.

[Infer a matrix shape](arrays/parameters/README.md), [look up a missing element](arrays/operations/README.md) and [multiply two matrices](arrays/operations/matmul.ava). Compare [a saved row in a native frame](arrays/native/README.md) with [an array passed across a call](arrays/calls/README.md).

[Link a matrix client twice](arrays/libraries/README.md#which-cell-would-expose-a-mistake) and see how a single observation can miss an incorrect result. Then try [appending a token](arrays/append.ava). Why does the caller still see an empty buffer?

## References and borrowing · Lesson 33

[Compare copies and loans](references/README.md), [exchange two rows](references/guarded-rows.ava) and [select a receiver before evaluating its argument](references/selected-receiver.ava). Then [scan into a caller's buffer](references/scanner.ava) and [reuse the prefix after a failed append](references/retry.ava).

[Follow a reference into a native frame](references/README.md#where-does-the-address-go), [borrow two empty rows](references/empty/rows.ava) and [check a nested enum transfer](references/verify/nested.ava). Then [relink a frozen client](references/libraries/README.md) after changing a library's borrowing permissions.

[Rename a contextual parameter](references/libraries/README.md#can-we-rename-a-contextual-parameter) and compare the linker diagnostic for the old object with the checker diagnostic for the old source. Repair the call and run the scanner again.

## Slices and views · Lesson 34

Start with the [guide to all three parts](views/README.md) for commands, expected results and rejected programs.

* **Part A** — [Limit a scanner to the occupied prefix](views/scanner.ava), [peek at the remaining tokens](views/native/remaining.ava) and [handle an oversized request](views/native/prefix-check.ava). [Borrow overlapping intervals](views/selection.ava) and [follow the descriptors through calls](views/frames.ava).
* **Part B** — [Select alternate columns](views/axes.ava), [check two bands before writing](views/bands.ava) and [copy a strided tile](views/tile.ava). [Name the dimensions of a matrix product](views/product.ava) and [use `.checked()` before writing an image](views/image.ava).
* **Part C** — Inspect a [seven-argument call](views/native/wide.ava) and [relink a client against a replacement library](views/libraries/README.md).

## Iteration and `for` loops · Lesson 35

[Follow the Part A examples](iteration/README.md) from a [shared update](iteration/doubling.ava) to a [labelled search](iteration/control.ava). Compare [two traversal orders](iteration/order.ava) and [multiply matrices using nested ranges](iteration/product.ava).

## Raw pointers and byte I/O · Lesson 36

[Compare the length of a read with the capacity of its buffer](pointers/prefix.ava). Then [check which object a pointer designates](pointers/README.md) and follow a selected cell through type inference, borrowing and [an indexed store](pointers/raw/put.ava). [The address tests](pointers/addresses.ava) exercise both compile-time and runtime updates.

## Memory allocation and resource ownership · Lesson 37

* [Follow a ticket through a call](ownership/README.md). Compare a move with a copy, replace an owner inside `defer` and follow its release through both return paths.
* [Reserve space in an arena](memory/README.md) and [build the two-pass scanner](allocated/README.md). Change the capacity by one byte and see which array survives the failed request.
* [Pass data between functions](sharing/README.md). Try a borrowed row, return an owner through two calls and recover a box from an error.
* [Change providers](providers/README.md). Borrow a scratch region, inspect the event log and link one calculator against three implementations.

## Growable collections · Lesson 38

[Choose a collection](collections/README.md) or start with a complete program.

| Collection | Everyday operation | Application |
| --- | --- | --- |
| ArrayList | [Insert and edit](collections/array-list.ava) | [Undo and redo](collections/array-list-history.ava) |
| HashMap | [Check stock](collections/hash-map.ava) | [Find the busiest route](collections/hash-map-counts.ava) |
| HashSet | [Deduplicate receipts](collections/hash-set.ava) | [Compare attendance](collections/hash-set-algebra.ava) |

* [Follow the fifth token](collections/README.md). Grow a list, recover an owner from a refused insertion and decide when to reset its arena.
* [Repair a collision across slot zero](collections/collisions.ava) and [read, edit or drain a table](collections/visits.ava).
* [Compare three inputs that add to 42](collections/report.ava). Use the first repeated digit to distinguish the reports, then [link a separate client](collections/check-boundary.sh).

* [Choose a stack, queue, deque, map, set or heap](collections/README.md#e--which-job-should-run-next) with growable or fixed storage. [Schedule work](collections/scheduler.ava) and [recover a refused box](collections/transfer-jobs.ava).

## Program arguments and environment · Lesson 47

[Follow arguments from the shell to main](process/README.md). In [score.ava](process/score.ava) the empty argument occupies a slot. Keeping it gives 42. Removing it gives -4.

```sh
./ava eval examples/process/score.ava -- source.ava 'two words' '' λ
```

[Return two borrowed views through a callback](process/views/indirect.ava) and check that the second call leaves the first result intact.

## Files and directories · Lesson 48

[Walk a path](filesystem/components.ava) without opening a file. Count the bytes in each name and give the root, current and parent components different weights. The result is 42.

```sh
./ava eval examples/filesystem/components.ava
```

On Linux x86-64, [inspect a directory](filesystem/README.md) and [publish its sorted inventory](filesystem/inventory.ava). Try a failed update and compare the previous report.

## Reading streams of bytes and text · Lesson 49

[Read tokens through a one-byte window](input/reader.ava). After a malformed number and an out-of-range percentage, the next valid value is 42.

```sh
./ava eval examples/input/reader.ava
```

[Compare memory, files and standard input](input/README.md). On Linux x86-64, [select lines by prefix](input/lines.ava) and try creating the same report twice.

[Application memory and files](host-files/README.md) · [Word counter](host-files/words.ava)
