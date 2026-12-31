# Calling back across the C boundary · Lesson 23, Sections 13–15

Start from the repository root. Build once and keep the same shell for the commands below. Use a fresh output directory on each attempt. The compiler leaves existing files alone.

```sh
cc -std=c17 -Wall -Wextra ava.c -o ava
dir=examples/function-types/callbacks
out=$(mktemp -d)
```

The examples target Linux x86-64. Compile the C providers with GCC or Clang on that target. On macOS replace `cc` in the following loop with `clang --target=x86_64-linux-gnu`. You can inspect the resulting objects on either system. Run the linked executables and the C host on Linux x86-64.

```sh
for name in pass/apply pass/named pass/other types/operations \
    required/present required/missing required/second required/adapter \
    required/stack required/registers required/private
do
    cc -std=c17 -O2 -ffreestanding -fno-asynchronous-unwind-tables \
        -fno-optimize-sibling-calls -c "$dir/$name.c" -o "$out/${name##*/}.o"
done
```

## Does C need the name?

In [main.ava](pass/main.ava), `abi "c"` tells Ava how C will call `twice`. The compiler keeps the name local. Compare [calling the supplied address](pass/apply.c) with [calling a global symbol](pass/named.c). We deliberately gave [the other twice](pass/other.c) a different calculation.

```sh
./ava emit obj "$dir/pass/main.ava" "$out/main.o" --no-prelude
./ava link "$out/main.o" "$out/apply.o" "$out/other.o" "$out/address"
./ava link "$out/main.o" "$out/named.o" "$out/other.o" "$out/name"
./ava show ir "$dir/pass/dispatch.ava" --no-prelude
./ava eval "$dir/pass/local.ava" --no-prelude
for name in dispatch public adapt
do
    ./ava build "$dir/pass/$name.ava" "$out/apply.o" "$out/$name" --no-prelude
done
```

| Example | What to look for | Result |
|---|---|---:|
| `address` | C calls the private address supplied by Ava. | 42 |
| `name` | C ignores the supplied address and calls the global `twice`. | 31 |
| [dispatch](pass/dispatch.ava) | Saving `apply` adds an indirect call in Ava. C still calls the operation indirectly. | 42 |
| [public](pass/public.ava) | Another Ava module can import [twice](pass/ops.ava) under an alias. Its C symbol remains local. | 42 |
| [adapt](pass/adapt.ava) | The wrapper supplies the context the C signature lacks. | 42 |
| [local](pass/local.ava) | Both bodies are available during compilation. Inspect `show ir` for the constant 42. | 42 |

On Linux, inspect the names and compare the relocations. In `address` only C makes an indirect call. In `dispatch` Ava also calls through a saved address. A direct call to `apply` uses `PLT32`. Taking its address uses `GOTPCREL`. On macOS use `llvm-nm` and `llvm-readelf` for these ELF files.

```sh
./ava emit obj "$dir/pass/dispatch.ava" "$out/dispatch.o" --no-prelude
nm "$out/main.o"
readelf -Wr "$out/main.o" "$out/dispatch.o"
```

## What can a callback carry?

Each client uses one or two functions from [operations.c](types/operations.c). Each executable should return 42.

```sh
for name in relay result predicate narrow visitor visit-zero
do
    ./ava build "$dir/types/$name.ava" "$out/operations.o" "$out/$name" --no-prelude
done
```

- [relay](types/relay.ava) sends an address to C and calls the function C returns.
- [result](types/result.ava) obtains an unsafe callback. The input 40 keeps the signed C addition in range.
- [predicate](types/predicate.ava) returns a Boolean for two different inputs.
- [narrow](types/narrow.ava) sends a negative byte in both directions.
- [visitor](types/visitor.ava) records 17 and 25 in C through two calls returning `void`.
- [visit-zero](types/visit-zero.ava) passes an operation with no arguments.

## When is a missing callback detected?

A function value in Ava promises a callable address. A check for zero catches one violation. The declaration must still describe the actual C signature, and the function must remain available while it is used.

Compile [result.ava](required/result.ava) once. Relink it with [identity](required/present.c) and with [a deliberately broken provider](required/missing.c).

```sh
./ava emit obj "$dir/required/result.ava" "$out/get.o" --no-prelude
./ava link "$out/get.o" "$out/present.o" "$out/present"
./ava link "$out/get.o" "$out/missing.o" "$out/missing"
for name in skipped indirect exercise use
do
    ./ava build "$dir/required/$name.ava" "$out/present.o" "$out/$name" --no-prelude
done
./ava build "$dir/required/skipped.ava" "$out/missing.o" "$out/skipped-null" --no-prelude
./ava build "$dir/required/indirect.ava" "$out/missing.o" "$out/indirect-null" --no-prelude
./ava build "$dir/required/exercise.ava" "$out/second.o" "$out/second" --no-prelude
./ava build "$dir/required/use.ava" "$out/adapter.o" "$out/adapter" --no-prelude
```

| Executable | What happens | Status |
|---|---|---:|
| `present`, `missing` | `run(false)` acquires the address before branching. The second provider fails at the acquisition. | 7, 1 |
| `skipped`, `skipped-null` | [Moving the call](required/skipped.ava) inside the branch skips the acquisition. | 7, 7 |
| `indirect`, `indirect-null` | [Calling the provider indirectly](required/indirect.ava) still checks its result. | 42, 1 |
| `exercise`, `second` | [The second acquisition](required/exercise.ava) discards its result. [The second provider](required/second.c) fails at line 7, column 14. | 42, 1 |
| `use`, `adapter` | [Two uses](required/use.ava) share one checked address. [The C adapter](required/adapter.c) translates an optional result into a fallback returning 7. | 42, 14 |

## What if C supplies the argument?

[private.c](required/private.c) receives an address from Ava and passes a callback into that [private entry](required/private.ava). In [stack.c](required/stack.c) six integers precede the callback. Inspect [the seventh parameter](required/stack.ava) in `show asm`. Ava loads it from `[rbp + 16]` before checking it.

```sh
for name in private stack
do
    for provider in present missing
    do
        ./ava build "$dir/required/$name.ava" "$out/$name.o" "$out/$provider.o" \
            "$out/$name-$provider" --no-prelude
    done
done
./ava build "$dir/required/registers.ava" "$out/registers.o" "$out/registers" --no-prelude
./ava show asm "$dir/required/registers.ava" --no-prelude
```

The present providers give 42. The missing providers exit with status 1 at the parameter declaration. [registers](required/registers.ava) returns 42. Locate the checks on `r8` and `r9`. Try replacing one of the two occurrences of `identity` in the call in [registers.c](required/registers.c) with `0` and rebuilding in a fresh directory. Replacing the first should point to `first` at 5:5. Replacing the second should point to `second` at 6:5.

## One calculation, three arrangements

Compare [a local definition](compare/local.ava), [a generated interface](compare/library.ava) and [a C declaration](compare/c.ava). Use [the source import](compare/source.ava) to see why the interpreter needs a body. The two Ava imports refer to the same [implementation](../libraries/apply/provider.ava).

```sh
./ava emit obj "$dir/../libraries/apply/provider.ava" "$out/math.o" \
    --as-library --module acme.math --no-prelude
cmp "$dir/../libraries/apply/math.ava" "$out/math.ava"
./ava build "$dir/compare/local.ava" "$out/local" --no-prelude
./ava build "$dir/compare/library.ava" "$out/math.o" "$out/library" --no-prelude
./ava build "$dir/compare/c.ava" "$out/apply.o" "$out/c" --no-prelude
./ava build "$dir/compare/source.ava" "$out/source" --no-prelude
./ava eval "$dir/compare/source.ava" --no-prelude
```

All four executables return 42. Why can the interpreter run [source.ava](compare/source.ava) without `math.o`? Follow the implementation of `apply` into the runtime IR, then check the undefined symbols of each client. On macOS substitute `llvm-nm` for `nm`.

```sh
for name in source library; do
    ./ava show ir "$dir/compare/$name.ava" --no-prelude
    ./ava emit obj "$dir/compare/$name.ava" "$out/$name.o" --no-prelude
    nm -u "$out/$name.o"
done
```

The source import gives the interpreter the body of `apply`. Look for `call_indirect.i32` inside it. Only `library.o` needs an external definition of `apply`. The interpreter stops at the external call in the Ava library and C clients.

Try a different operation without changing the original clients. The two imports are relative to each client, so keep the same directory layout in the temporary copy.

```sh
mkdir -p "$out/callbacks/compare" "$out/libraries/apply"
cp "$dir/../libraries/apply/provider.ava" "$out/math.ava" "$out/libraries/apply/"
for name in local library c source; do
    sed 's/apply(double, 21)/apply(add_ten, 21)/' "$dir/compare/$name.ava" > "$out/callbacks/compare/$name.ava"
done
changed="$out/callbacks/compare"
./ava build "$changed/local.ava" "$out/local-add" --no-prelude
./ava build "$changed/library.ava" "$out/math.o" "$out/library-add" --no-prelude
./ava build "$changed/c.ava" "$out/apply.o" "$out/c-add" --no-prelude
./ava build "$changed/source.ava" "$out/source-add" --no-prelude
./ava eval "$changed/source.ava" --no-prelude
```

Each new client returns 31. We reused both provider objects.

## Run the linked examples on Linux x86-64

The loop prints each status, including the four `-add` clients from the previous step. The five intentional failures also print diagnostics on standard error.

```sh
for name in address name dispatch public adapt relay result predicate narrow visitor visit-zero \
    present missing skipped skipped-null indirect indirect-null exercise second use adapter \
    private-present private-missing stack-present stack-missing registers local library c source \
    local-add library-add c-add source-add
do
    chmod +x "$out/$name"
    exit_code=0
    "$out/$name" || exit_code=$?
    printf '%s returned %s\n' "$name" "$exit_code"
done
```

## What happens to a C host?

On Linux x86-64, build [the Ava library](required/host.ava) and the [C host](required/host.c) separately. The last command deliberately supplies a null callback. Run it in its own process because a fatal Ava diagnostic terminates the host.

```sh
./ava emit obj "$dir/required/host.ava" "$out/host.o" --as-library --no-prelude
cc -std=c17 -no-pie "$dir/required/host.c" "$out/host.o" -o "$out/host"
"$out/host"
"$out/host" null
```

The first run prints `result = 7`, `host continued` and `cleanup`. The second stops at the incoming parameter with status 1, before the body can return 7. Even this unused callback must be present.
