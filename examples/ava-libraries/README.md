# Compiling Ava libraries · Lesson 22

Run the commands in order from the repository root. You can generate and inspect Linux objects on macOS using LLVM tools. Run the executables on Linux x86-64. Use a fresh output directory each time because Ava refuses to overwrite existing files.

## Start with the source

[distinct.ava](distinct.ava) imports [provider.ava](provider.ava) directly. The interpreter can execute the body of `affine`.

```sh
cc -std=c17 -Wall -Wextra ava.c -o ava
dir=examples/ava-libraries
./ava run "$dir/distinct.ava" --no-prelude
```

Expect `42`. The caller supplies `10`, uses the default offset of `2` and passes a scale of `4`.

## Which functions does the library keep?

```sh
./ava check "$dir/provider.ava" --as-library --module acme.math --no-prelude
./ava show ir "$dir/provider.ava" --as-library --module acme.math --no-prelude
./ava show names "$dir/api.ava" --as-library --module acme.math --no-prelude
./ava show ir "$dir/api.ava" --as-library --module acme.math --no-prelude
```

The first command prints `check ok`. The library name `acme.math` identifies the provider. Try two different roots for that library.

| Root | Public names | Bodies in runtime IR |
|---|---|---|
| [provider.ava](provider.ava) | `affine`, `double` | `twice`, `affine`, `double` |
| [api.ava](api.ava) | `times_two`, `twice_value` | `twice`, `double` |

In the second name table, both aliases point to function 2. Its one body calls the private helper `twice`.

## Check the client on its own

The [client](client/main.ava) imports only [math.ava](client/math.ava). Copy the `client` directory elsewhere to try the same commands without the provider source.

```sh
client="$dir/client"
./ava check "$client/main.ava" --no-prelude
./ava show calls "$client/main.ava" --no-prelude
./ava show typed "$client/main.ava" --no-prelude
./ava show eval-ir "$client/main.ava" --no-prelude
./ava show ir "$client/main.ava" --no-prelude
```

The first two commands print

```text
check ok
module 0  5:21  score -> function 1 (Ava module "acme.math", function affine)
```

The group acknowledges responsibility for the handwritten declarations. Its member `score` is safe to call. In the typed tree, find the binding that supplies `scale`. In the evaluation IR, find the default for `offset`. In the runtime IR the two meet at the call.

```text
    %0 = const.i32 4
    %1 = const.i32 10
    %2 = const.i32 2
    %3 = call.i32 @f1.score(%1, %2, %0)
```

Try replacing `math.score(10)` with `math.score(offset = 2, value = 10) with (scale = 4)`. The evaluation order changes. The function still receives `10`, `2` and `4` in that order.

## Can we avoid executing the external call?

```sh
./ava run "$client/choose.ava" --no-prelude
./ava show ir "$client/choose.ava" --no-prelude
```

[choose.ava](client/choose.ava) prints `42`. Only `main` remains in the runtime IR. Try `choose(false)` and observe when Ava first needs the missing implementation. Repeat both cases with `let` in place of `const`.

| Declaration | Interpreter | Does the client object need the library? |
|---|---|---|
| `const result = choose(true)` | 42 | No |
| `const result = choose(false)` | Compile-time error | No object is produced |
| `let result = choose(true)` | 42 | Yes, both branches remain |
| `let result = choose(false)` | Runtime error | Yes |

## Which spelling reaches the linker?

```sh
./ava show link-names "$dir/provider.ava" --as-library --module acme.math --no-prelude
./ava show link-names "$client/main.ava" --no-prelude
```

```text
export ava_v1.m2.acme.math.affine.safe.p2.i32.i32.c1.scale.i32.r.i32
export ava_v1.m2.acme.math.double.safe.p1.i32.c0.r.i32
extern ava_v1.m2.acme.math.affine.safe.p2.i32.i32.c1.scale.i32.r.i32
```

The client calls `score`. Its declaration requests `affine` from `acme.math`. This view lists declarations before unused calls are removed. Compare it with the undefined symbols in the actual object.

## Link an independent client

The [independent client](independent/main.ava) uses the original name and passes `scale` explicitly. Its [interface](independent/math.ava) describes just the function it needs. Copy these two files to a fresh directory and compile the client before building the library.

```sh
out=$(mktemp -d)
cp "$dir/independent/main.ava" "$dir/independent/math.ava" "$out/"
./ava emit obj "$out/main.ava" "$out/main.o" --no-prelude
./ava emit obj "$dir/provider.ava" "$out/math.o" --as-library --module acme.math --no-prelude
./ava link "$out/main.o" "$out/math.o" "$out/app"
./ava link "$out/math.o" "$out/main.o" "$out/reversed"
./ava build "$client/main.ava" "$out/math.o" "$out/score" --no-prelude
./ava build "$client/choose.ava" "$out/local" --no-prelude
```

On Linux x86-64, each programme exits with status `42`. For example, run

```sh
chmod +x "$out/app"
"$out/app"
echo $?
```

Try `./ava link "$out/main.o" "$out/alone"`. Expect an undefined symbol for `acme.math.affine` at `.text+0x4f`. The `local` build above succeeds without `math.o` because the required evaluation of `choose(true)` removed the call.

## Count names and calls

Build [api.ava](api.ava) as an alternative root of `acme.math`. Link each client with this object alone.

```sh
./ava emit obj "$dir/api.ava" "$out/api.o" --as-library --module acme.math --no-prelude
./ava emit obj "$client/names.ava" "$out/names.o" --no-prelude
./ava emit obj "$client/both.ava" "$out/both.o" --no-prelude
./ava link "$out/names.o" "$out/api.o" "$out/names"
./ava link "$out/both.o" "$out/api.o" "$out/both"
```

Inspect the symbols and relocations with GNU tools on Linux. On macOS, substitute `llvm-nm` and `llvm-readelf`.

```sh
nm -g "$out/api.o"
nm -u "$out/names.o" "$out/both.o"
readelf -rW "$out/names.o" "$out/both.o"
```

| Client | Undefined Ava symbols | Call relocations | Exit status |
|---|---:|---:|---:|
| [names.ava](client/names.ava) | 1 | 2 | 42 |
| [both.ava](client/both.ava) | 2 | 2 | 42 |

In `api.o`, look for `times_two` and `twice_value` at the same address. Remove the second alias in a copy of the library. Only the second client now fails to link.

## Cross the library boundary

```sh
./ava emit obj "$dir/addition/integers.ava" "$out/integers.o" --as-library --module acme.integers --no-prelude
./ava emit obj "$dir/addition/clock.ava" "$out/clock.o" --as-library --module acme.clock --no-prelude
./ava build "$dir/addition/main.ava" "$out/integers.o" "$out/clock.o" "$out/two" --no-prelude

./ava emit obj "$dir/boundary/provider.ava" "$out/probe.o" --as-library --module acme.probe --no-prelude
./ava build "$dir/boundary/main.ava" "$out/probe.o" "$out/probe" --no-prelude

./ava emit obj "$dir/trace/provider.ava" "$out/trace.o" --as-library --module acme.trace --no-prelude
./ava build "$dir/trace/main.ava" "$out/trace.o" "$out/trace" --no-prelude
```

- [Two libraries](addition/main.ava) both export `add`. The module names distinguish the two definitions. The result is `33 + 9 = 42`.
- [Mixed arguments](boundary/main.ava) exercise a signed byte, unit, a Boolean and a stack argument. The result is `-7 + 1 + 2 + 3 + 4 + 39 = 42`.
- [The failing client](trace/main.ava) exits with status `1`. The diagnostic points to the division in [the provider](trace/provider.ava) and includes one caller note for `divide`. The trace ends before it reaches the other object.

To run any of these on Linux x86-64, repeat the commands for `app` with `two`, `probe` or `trace` in its place.
