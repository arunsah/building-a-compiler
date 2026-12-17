# Ava by example

Each listed entry point is a complete programme. Some programmes import helper files. The result column gives the value of `main`. Run these commands from the repository root with the compiler for the lesson you are reading.

```sh
cc -std=c17 -Wall -Wextra ava.c -o ava
./ava check examples/arithmetic.ava
./ava run examples/arithmetic.ava
```

The last command prints `42`. The interpreter displays the whole result. A Linux executable exposes only the low eight bits through `echo $?`, which matters for [power.ava](functions/power.ava).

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

Start with [modules/main.ava](modules/main.ava) and [modules/math.ava](modules/math.ava). Run `./ava run examples/modules/main.ava` from the repository root. The result is `42`. Which file supplies the default value of `factor`?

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
./ava run examples/intrinsics/ordinary.ava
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
./ava run examples/intrinsics/compare.ava
./ava run examples/intrinsics/compare.ava --enable sparse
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
./ava run "$src"
./ava show asm "$src"
./ava show bytes "$src" --cpu-features +popcnt
./ava show bytes "$src" --cpu-features +popcnt --enable sparse
```

The interpreter returns `3`. With `+popcnt`, look for `popcnt eax, eax` inside `hamming_distance`. The sparse build keeps the loop. Change `let distance` to `const distance` in a copy to see both calls disappear from the runtime IR.

You can inspect these listings on any compiler host. Run a specialised executable only on x86-64 Linux with POPCNT support.

## Sharing constants across modules · Lesson 16

At the third checkpoint, use `show calls` to check names and types, then `show eval-ir` to inspect the calculations before execution. Follow each `module_const` request to the declaration with the same index. A `default` request identifies a function and parameter instead.

```sh
./ava show names examples/constants/shadow.ava --no-prelude
./ava show calls examples/constants/main.ava --no-prelude
./ava show eval-ir examples/constants/diamond.ava --no-prelude
./ava show eval-ir examples/constants/context.ava --no-prelude
```

For programs with module constants, `check` evaluates the initialisers and parameter defaults. If they succeed, this intermediate compiler stops with `runtime IR for module constants is not available yet` and exits with status 1. Section 15 will replace the requests with their results. You can already use `check` to reproduce evaluation errors.

| Program | What to look for |
|---|---|
| [local.ava](constants/local.ava) | Run the original local bit count with `./ava run examples/constants/local.ava`. It prints `2`. |
| [main.ava](constants/main.ava) | Find the call to `pop_count` in [flags.ava](constants/flags.ava). The argument is a private constant declared later. |
| [imports.ava](constants/imports.ava) | Follow a qualified name, an alias and a re-export through [api.ava](constants/api.ava) to the same declaration. |
| [shadow.ava](constants/shadow.ava) | Compare the local `ACTIVE` with `flags.ACTIVE`. Each file has its own `MASK`. |
| [types.ava](constants/types.ava) | Use `show typed` to compare addition in `u16` with widening a byte after addition. All constants here are local. |
| [buffer.ava](constants/buffer.ava) | Follow the type of `BUFFER_SIZE` back to `KIB`. In a copy, remove the `usize` suffix from `1024` and check the multiplication on line 1. |
| [sum.ava](constants/sum.ava) | Two mutable locals in a loop compute one immutable result, 21. |
| [diamond.ava](constants/diamond.ava) | Five reads refer to four declarations. Both branches share `BASE`, giving `RESULT = 42`. |
| [cycle.ava](constants/cycle.ava) | In separate copies, remove `: i32` to see a type cycle with `show calls`, or change `false` to `true` to see a value cycle with `check`. |
| [recursive.ava](constants/recursive.ava) | Each call calculates its own `part`. The six contributions add up to 42. |
| [default.ava](constants/default.ava) | Supplying 42 breaks the dependency between `VALUE` and the default for `x`. Omit 42 in a copy and use `check` to see the cycle. |
| [context.ava](constants/context.ava) | An explicit scale of 7 produces `VALUE = 42`. The next call uses 42 as its default scale and produces 84. |
