# Calling Ava from C · Lesson 21

Run these commands from the repository root. Use fresh output names because Ava refuses to overwrite an existing object. Run the linking and execution examples on Linux x86-64 with a C compiler.

## Who supplies the definition?

[caller.c](caller.c) supplies the C entry function and expects another object to supply `answer`. On Linux x86-64, compile just the caller.

```sh
cc -std=c17 -Wall -Wextra ava.c -o ava
dir=examples/exports
cc -c "$dir/caller.c" -o caller.o
nm caller.o
```

```text
                 U answer
0000000000000000 T main
```

On macOS, use `clang --target=x86_64-linux-gnu -ffreestanding -c "$dir/caller.c" -o caller.o` and `llvm-nm caller.o` to inspect the same target.

[provider.ava](provider.ava) contains the matching definition. It has no Ava entry point, so we tell the compiler to check it as a library.

```sh
./ava check "$dir/provider.ava" --as-library --no-prelude
./ava eval "$dir/contextual.ava" --no-prelude
./ava eval "$dir/square.ava" --no-prelude
```

```text
check ok
42
36
```

In [contextual.ava](contextual.ava), the function named `export` is an ordinary helper. In [square.ava](square.ava), the compiler evaluates `square(6)` while compiling `main`. Inspect `show ir` to see why the body of `square` survives.

## Where does the traversal begin?

```sh
./ava show ir "$dir/roots.ava" --no-prelude | grep '^fn '
./ava show ir "$dir/roots.ava" --as-library --no-prelude | grep '^fn '
```

[roots.ava](roots.ava) retains `twice`, `answer` and `main` as a program. The library retains just `twice` and `answer`. Neither needs the public Ava function `square`.

In [notify.ava](notify.ava), compare `show eval-ir` with `show ir` in library mode. The compiler evaluates `seed()` and keeps the call to `twice`. Change `pub fn notify` to `pub export "c" fn notify` and look for the new call to `record` in the runtime IR.

## Which names reach C?

```sh
./ava show names "$dir/alias.ava" --as-library --no-prelude
./ava show ir "$dir/alias.ava" --as-library --no-prelude | grep '^fn '
./ava show ir "$dir/folded.ava" --as-library --no-prelude | grep '^fn '
./ava show ir "$dir/wildcard.ava" --as-library --no-prelude | grep '^fn '
```

| Root file | Selected C names | Bodies in runtime IR |
|---|---|---|
| [alias.ava](alias.ava) | `answer`, `add` | `answer`, `add`, `twice` |
| [folded.ava](folded.ava) | `answer`, `add` | `answer`, `add` |
| [wildcard.ava](wildcard.ava) | `add`, `twice` | `add`, `twice` |

Follow `pub sum -> function 1` in the first name table. The IR calls that function `f1.add`. The alias changes its Ava spelling. The C name comes from [add.ava](math/add.ava).

The wildcard reaches that same definition again through [api.ava](math/api.ava). Count the bodies of `add` and check whether the compiler visited [extra/square.ava](math/extra/square.ava).

## Link the same caller twice · Section 5

Keep the Linux x86-64 `caller.o` from the first example. Each library supplies `answer`. The C runtime supplies startup code.

```sh
./ava emit obj "$dir/provider.ava" provider.o --as-library --no-prelude
./ava emit obj "$dir/alias.ava" alias.o --as-library --no-prelude
nm provider.o alias.o
cc caller.o provider.o -o direct
./direct
echo $?
cc caller.o alias.o -o indirect
./indirect
echo $?
```

Both exit statuses are `42`. In `alias.o`, look for uppercase `T` beside `answer` and `add`, and lowercase `t` beside the local helper whose name ends in `twice`.

## Where do the arguments arrive? · Sections 6–7

[The C caller](parameters/caller.c) passes a signed byte, a Boolean and a seventh argument on the stack to [three exports](parameters/narrow.ava). [Subtraction](parameters/difference.ava) makes a register swap visible.

```sh
p="$dir/parameters"
./ava emit obj "$p/narrow.ava" narrow.o --as-library --no-prelude
cc "$p/caller.c" narrow.o -o narrow
./narrow
./ava emit obj "$p/difference.ava" difference.o --as-library --no-prelude
cc "$p/difference.c" difference.o -o difference
./difference
```

```text
widen(-3) = -3
flag(false) = 7
seventh = 38
7
```

Compare [eight C parameters](parameters/probe.ava) with [nine Ava parameters](parameters/pick.ava). The two unit parameters in `pick` take no space. Its seventh physical argument, `g`, arrives at `[rbp + 16]` and goes into `[rbp - 56]`.

```sh
./ava show asm "$p/probe.ava" --as-library --no-prelude
./ava show asm "$p/pick.ava" --no-prelude
./ava eval "$p/pick.ava" --no-prelude
```

The last command prints `42`.

## Observe a void call · Section 8

[The host](observer/caller.c) defines `calls` and `last_value`. It calls `notify` and prints the values that [the C observer](observer/observer.c) writes. Use this observer for both links. The Lesson 20 observer also defines `record`, but it takes an unsigned argument and writes to private storage. The linker cannot check that difference.

Link the same C objects first with [one call](observer/notify.ava), then with [a loop](observer/loop.ava).

```sh
obs="$dir/observer"
cc -c "$obs/caller.c" -o host.o
cc -c "$obs/observer.c" -o observer.o
./ava emit obj "$obs/notify.ava" notify.o --as-library --no-prelude
./ava emit obj "$obs/loop.ava" loop.o --as-library --no-prelude
cc host.o notify.o observer.o -o once
./once
cc host.o loop.o observer.o -o repeated
./repeated
```

```text
calls = 1, last value = 42
calls = 3, last value = 42
```

Find the single `call.c.void` instruction and the single relocation for `record`. The loop reaches that instruction three times. Try linking without `observer.o` to see which name the linker still needs.

```sh
./ava show ir "$obs/loop.ava" --as-library --no-prelude
readelf -rW loop.o
```

Finally, [calculate](observer/preserve.ava) keeps `19 * 2` across the call to `record`. Use [its own host](observer/preserve.c) with the same observer.

```sh
./ava emit obj "$obs/preserve.ava" preserve.o --as-library --no-prelude
cc "$obs/preserve.c" preserve.o observer.o -o preserved
./preserved
```

```text
calls = 1, last value = 19, result = 42
```

## Where does the trace stop? · Section 9

In [sample.ava](trace/sample.ava), `again` calls the [C bridge](trace/caller.c), which calls back into `calculate`. Compile the same host twice on Linux x86-64.

```sh
t=examples/exports/trace
./ava emit obj "$t/sample.ava" sample.o --as-library --no-prelude
cc -O0 -fno-omit-frame-pointer "$t/caller.c" sample.o -o debug-host
cc -O2 -fomit-frame-pointer "$t/caller.c" sample.o -o fast-host
./debug-host again
./fast-host again
```

Both invocations intentionally exit with status 1 and print the same trace.

```text
examples/exports/trace/sample.ava:2:8: runtime error: zero divisor
examples/exports/trace/sample.ava:6:5: note: called 'divide' here
examples/exports/trace/sample.ava:10:5: note: called 'middle' here
```

Compare `objdump -d --disassemble=bridge` on the two hosts. The compiler may turn the call to `calculate` into a jump. Either way, the trace table contains only the two local calls. The relocation for `bridge` remains.

```sh
./ava show bytes "$t/sample.ava" --as-library --no-prelude
readelf -rW sample.o
```

Try [local.ava](trace/local.ava) with the same caller and the `again` argument. The call to the exported `calculate` now comes from a body in this object, so it earns a caller note. For the opposite case, link [read.ava](trace/read.ava) with [read.c](trace/read.c). The external call needs a relocation, but the division fails with no caller notes.

## What happens to the other thread? · Section 10

Use `sample.o` from Section 9. [The worker](trace/worker.c) deliberately calls `calculate(0)`. Run it in its own process. A fatal Ava error terminates the entire host and skips its normal C exit handlers.

```sh
cc -pthread "$t/worker.c" sample.o -o worker
./worker
echo $?
```

Expect the same three diagnostic lines and status `1`. None of the three host messages appears.

For the successful case, run `cp "$t/worker.c" success.c`. In `success.c`, replace the entire `worker` function with the following definition.

```c
static void *worker(void *unused) {
    (void)unused;
    int64_t result = calculate(2);
    fprintf(stderr, "result = %lld\n", (long long)result);
    return NULL;
}
```

Reuse the same Ava object.

```sh
cc -pthread success.c sample.o -o success
./success
echo $?
```

```text
result = 42
host continued
cleanup
0
```

The main thread waits for the worker before printing `host continued`. Returning from `main` runs the registered cleanup function.

To exercise the other paths, substitute [overflow.ava](trace/overflow.ava), [shift.ava](trace/shift.ava) or [deep.ava](trace/deep.ava) for `sample.ava`. Emit each as a separate library and link it with the worker. The first two report signed quotient overflow and an invalid shift respectively. The recursive example stops after eight caller notes.

## Who needs the source? · Section 11

Reuse `caller.o` from the first example with [a revised provider](revised.ava). Run `./direct` from Section 5 again to compare the two exit statuses.

```sh
dir=examples/exports
./ava emit obj "$dir/revised.ava" revised.o --as-library --no-prelude
cc caller.o revised.o -o revised
./revised
echo $?
./direct
echo $?
```

The new program returns 43. The original still returns 42.

Now give the same [math library](boundary/math.ava) to a [C caller](boundary/client.c) and an [Ava caller](boundary/external.ava). Both objects need the symbol `math_add`. Each executable returns 42.

```sh
b=examples/exports/boundary
./ava emit obj "$b/math.ava" math.o --as-library --no-prelude
cc -c "$b/client.c" -o client.o
./ava emit obj "$b/external.ava" external.o --no-prelude
nm -u client.o external.o
nm math.o
cc client.o math.o -o from-c
./ava link external.o math.o from-ava
chmod +x from-ava
./from-c
echo $?
./from-ava
echo $?
```

Compare [an import](boundary/source.ava) with [an external declaration used in a constant](boundary/constant.ava).

```sh
./ava show ir "$b/source.ava" --no-prelude
./ava build "$b/constant.ava" math.o constant --no-prelude
```

The import supplies the body and leaves `const.i32 42` in the runtime IR. The last command intentionally fails with `external call requires native execution`. The compiler must evaluate the constant before the linker receives `math.o`.
