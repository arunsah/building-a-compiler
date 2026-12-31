# Compiling Ava libraries · Lesson 22

Run the commands in order from the repository root. You can generate and inspect Linux objects on macOS using LLVM tools. Run the executables on Linux x86-64. Use a fresh output directory each time because Ava refuses to overwrite existing files.

## Start with the source

[distinct.ava](distinct.ava) imports [provider.ava](provider.ava) directly. The interpreter can execute the body of `affine`.

```sh
cc -std=c17 -Wall -Wextra ava.c -o ava
dir=examples/ava-libraries
./ava eval "$dir/distinct.ava" --no-prelude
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

In a scratch copy, try replacing `math.score(10)` with `math.score(offset = 2, value = 10) with (scale = 4)`. The evaluation order changes. The function still receives `10`, `2` and `4` in that order.

## Can we avoid executing the external call?

```sh
./ava eval "$client/choose.ava" --no-prelude
./ava show ir "$client/choose.ava" --no-prelude
```

[choose.ava](client/choose.ava) prints `42`. Only `main` remains in the runtime IR. In a copy beside its interface, try `choose(false)` and observe when Ava first needs the missing implementation. Repeat both cases with `let` in place of `const`. Keep the original files for the link experiment below.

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
mkdir "$out/handwritten"
cp "$dir/independent/main.ava" "$dir/independent/math.ava" "$out/handwritten/"
./ava emit obj "$out/handwritten/main.ava" "$out/main.o" --no-prelude
./ava emit obj "$dir/provider.ava" "$out/math.o" --as-library --module acme.math --no-prelude
./ava link "$out/main.o" "$out/math.o" "$out/app"
./ava link "$out/math.o" "$out/main.o" "$out/reversed"
./ava build "$client/main.ava" "$out/math.o" "$out/score" --no-prelude
./ava build "$client/choose.ava" "$out/local" --no-prelude
```

On Linux x86-64, each program exits with status `42`. Try the first one.

```sh
chmod +x "$out/app"
"$out/app"
echo $?
```

Compare `$out/handwritten/math.ava` with the generated `$out/math.ava`. Both describe `affine`. The compiler also included the other public function, `double`. Does that extra declaration change this caller? Copy only the client source next to the generated file.

```sh
cp "$out/handwritten/main.ava" "$out/"
./ava emit obj "$out/main.ava" "$out/full.o" --no-prelude
cmp "$out/main.o" "$out/full.o"
```

`cmp` prints nothing. Both objects request the same definition of `affine`. A client calling `double` would need the extra declaration.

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

## Generate an interface and an object together

The [provider](defaults/math.ava) uses a private constant and a private function to calculate its defaults. Preview the interface, then ask Ava to compile the library.

```sh
defaults="$dir/defaults"
pkg="$out/defaults"
mkdir "$pkg"
./ava show interface "$defaults/math.ava" --as-library --module acme.math --no-prelude > "$out/preview.txt"
./ava emit obj "$defaults/math.ava" "$pkg/math.o" --as-library --module acme.math --no-prelude
cmp "$out/preview.txt" "$pkg/math.ava"
cat "$pkg/math.ava"
```

`cmp` prints nothing. The generated file contains both defaults as typed values.

```ava
// ava-interface format=1 abi=ava_v1 target=x86_64-linux
unsafe extern "ava" module "acme.math" {
    pub fn affine(value: i32, scale: i32 = 2i32) -> i32 with (bias: i32 = 4i32)
}
```

Copy the clients next to the generated interface. This lets us try the library without giving the clients access to its private declarations.

```sh
cp "$defaults/main.ava" "$defaults/context.ava" "$defaults/limits-client.ava" "$pkg/"
./ava build "$pkg/main.ava" "$pkg/math.o" "$out/defaulted" --no-prelude
./ava build "$pkg/context.ava" "$pkg/math.o" "$out/context" --no-prelude
./ava emit obj "$defaults/limits.ava" "$pkg/limits.o" --as-library --module acme.limits --no-prelude
./ava build "$pkg/limits-client.ava" "$pkg/limits.o" "$out/limits" --no-prelude
```

| Linux executable | What the caller supplies | Exit status |
|---|---|---:|
| [defaulted](defaults/main.ava) | `19`, default scale `2`, default bias `4` | 42 |
| [context](defaults/context.ava) | `19`, default scale `2`, local bias `5` | 43 |
| [limits](defaults/limits-client.ava) | [Signed and unsigned limits, a Boolean and unit](defaults/limits.ava) | 42 |

## Can we rename both files?

Keep using the library from [defaults/math.ava](defaults/math.ava). Its `affine(19)` uses a scale of 2 and a bias of 4. The [new client](defaults/renamed.ava) imports `vendor/renamed.ava` as `calc`. The provider still calls itself `acme.math`.

```sh
mkdir "$out/moved"
cp "$pkg/math.ava" "$out/moved/renamed.ava"
cp "$pkg/math.o" "$out/ship.o"
./ava emit obj "$defaults/renamed.ava" "$out/renamed.o" --library vendor="$out/moved" --no-prelude
./ava link "$out/renamed.o" "$out/ship.o" "$out/renamed"
```

On Linux x86-64, `renamed` returns `42`. Use `nm -u "$out/renamed.o"` and `nm -g "$out/ship.o"` (`llvm-nm` on macOS). The caller needs the same name that the library defines.

```text
ava_v1.m2.acme.math.affine.safe.p2.i32.i32.c1.bias.i32.r.i32
```

## Which library supplies a re-export?

Build [arithmetic](forwarding/arithmetic.ava) first. Put [math.ava](forwarding/math.ava) beside the generated `arithmetic.ava` so its import sees only the external declaration. Put the resulting pair in a separate directory for the client.

```sh
fwd="$dir/forwarding"
mkdir "$out/lib" "$out/dist" "$out/wrapped"
cp "$fwd/math.ava" "$fwd/wrapper.ava" "$out/lib/"
./ava emit obj "$fwd/arithmetic.ava" "$out/lib/arithmetic.o" --as-library --module acme.arithmetic --no-prelude
./ava emit obj "$out/lib/math.ava" "$out/dist/math.o" --as-library --module acme.math --no-prelude
cat "$out/dist/math.ava"
cp "$fwd/sum.ava" "$fwd/square.ava" "$fwd/main.ava" "$out/dist/"
./ava build "$out/dist/sum.ava" "$out/lib/arithmetic.o" "$out/sum" --no-prelude
./ava build "$out/dist/square.ava" "$out/dist/math.o" "$out/square" --no-prelude
./ava build "$out/dist/main.ava" "$out/dist/math.o" "$out/lib/arithmetic.o" "$out/combined" --no-prelude
```

Look for `add as sum` under `acme.arithmetic` and `square` under `acme.math`. Each client imports only `math.ava`. The calls determine which objects to link.

| Client | Required objects | Exit status |
|---|---|---:|
| [sum](forwarding/sum.ava) | `arithmetic.o` | 42 |
| [square](forwarding/square.ava) | `math.o` | 36 |
| [combined](forwarding/main.ava) | Both | 42 |

Now give `sum` its own [Ava body](forwarding/wrapper.ava) and rebuild the same client.

```sh
./ava emit obj "$out/lib/wrapper.ava" "$out/wrapped/math.o" --as-library --module acme.math --no-prelude
cp "$fwd/sum.ava" "$out/wrapped/"
./ava build "$out/wrapped/sum.ava" "$out/wrapped/math.o" "$out/lib/arithmetic.o" "$out/wrapper" --no-prelude
```

The result is still `42`. This time the client calls `acme.math.sum`, which calls `acme.arithmetic.add`. Both objects are required. To see the difference, keep a copy of each client object and inspect the call relocation. On macOS use `llvm-readelf`.

```sh
./ava emit obj "$out/dist/sum.ava" "$out/direct.o" --no-prelude
./ava emit obj "$out/wrapped/sum.ava" "$out/wrapped.o" --no-prelude
readelf -rW "$out/direct.o" "$out/wrapped.o"
```

Each caller has one `R_X86_64_PLT32` relocation. The first names `acme.arithmetic.add` and the second names `acme.math.sum`. The additional call lives in the wrapper. Even a client that uses only `square` needs `arithmetic.o` when linked with this wrapper because Ava resolves every relocation in the supplied objects.

## Protect the source file

For a named Ava library, the compiler replaces the final `.o` with `.ava` or appends `.ava` if the output has no `.o` suffix. Try emitting the forwarding library to `$out/lib/math.o`. Its companion path would be `$out/lib/math.ava`, the source we just copied. Ava refuses to overwrite it and leaves no `math.o` there.

## What changes when we replace a library?

Continue with [Sections 12 and 13](versions/README.md). Diagnose a change in contextual parameter order, link two versions into one program, and find the byte that changes when a client picks up a new default. The final example distributes an Ava source file alongside a compiled function.
