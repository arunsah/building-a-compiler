# Replacing an Ava library · Lesson 22, Sections 12–13

Which changes can an existing application pick up by relinking? Start from the repository root. These commands put the compiler, generated interfaces, objects and executables in a fresh directory. Run the commands in order. Two links below deliberately fail.

```sh
repo=$PWD
examples="$repo/examples/ava-libraries"
versions="$examples/versions"
out=$(mktemp -d)
cc -std=c17 -Wall -Wextra ava.c -o "$out/ava"
cd "$out"
```

You can compile, inspect and link the objects on macOS. Run the executables on Linux x86-64.

## Why did the link fail?

Compare [first.ava](roles/first.ava) with [second.ava](roles/second.ava). Both define `acme.math.affine`. The order of `scale` and `bias` changes. Compile the [client](roles/main.ava) against the first interface and keep its object.

```sh
mkdir v1 v2 both
./ava emit obj "$versions/roles/first.ava" v1/math.o --as-library --module acme.math --no-prelude
./ava emit obj "$versions/roles/second.ava" v2/math.o --as-library --module acme.math --no-prelude
cp "$versions/roles/main.ava" v1/
./ava emit obj v1/main.ava main.o --no-prelude
./ava link main.o v1/math.o matched
```

On Linux x86-64, run any executable below the same way as `matched`.

```sh
chmod +x matched
./matched
echo $?
```

Expect `42`. Now try these two links individually. Each should exit with status `1` and leave its output path free.

```sh
./ava link main.o missing
./ava link main.o v2/math.o mismatched
```

Both errors point at `main.o: .text+0x4f`. With no provider, the linker says it found no `ava_v1` definition of `acme.math.affine`. With the second provider, look for these lines.

```text
  expected: fn acme.math.affine(i32) -> i32 with (scale: i32, bias: i32)
  provided: fn acme.math.affine(i32) -> i32 with (bias: i32, scale: i32) [v2/math.o]
```

## Can both definitions coexist?

Compile [left.ava](roles/left.ava) beside the first interface and [right.ava](roles/right.ava) beside the second. The [application](roles/combine.ava) imports the two clients.

```sh
cp "$versions/roles/left.ava" v1/
cp "$versions/roles/right.ava" v2/
./ava emit obj v1/left.ava both/left.o --as-library --module clients.left --no-prelude
./ava emit obj v2/right.ava both/right.o --as-library --module clients.right --no-prelude
cp "$versions/roles/combine.ava" both/
./ava emit obj both/combine.ava combine.o --no-prelude
./ava link combine.o both/left.o both/right.o v1/math.o v2/math.o both/app
./ava link v2/math.o v1/math.o both/right.o both/left.o combine.o both/reversed
```

Both executables return `84`. Each client asks for its own argument order. Try leaving out `v1/math.o`. The failed reference now comes from `both/left.o`. An identical public `fn zero() -> i32` in both providers would be a duplicate definition even if neither client called it.

## Which file contains the default?

The [original library](offset/provider.ava) and [its revision](offset/revised.ava) differ in the default for the ordinary parameter `offset`. Copy just [the client source](../independent/main.ava) beside each generated interface. It supplies `10` and a contextual `scale` of `4`.

```sh
mkdir old new
./ava emit obj "$versions/offset/provider.ava" old/math.o --as-library --module acme.math --no-prelude
./ava emit obj "$versions/offset/revised.ava" new/math.o --as-library --module acme.math --no-prelude
cp "$examples/independent/main.ava" old/
cp "$examples/independent/main.ava" new/
cmp old/math.o new/math.o
./ava show ir old/main.ava --no-prelude
./ava show ir new/main.ava --no-prelude
./ava emit obj old/main.ava old/main.o --no-prelude
./ava emit obj new/main.ava new/main.o --no-prelude
./ava link old/main.o old/math.o original
./ava link old/main.o new/math.o relinked
./ava link new/main.o new/math.o rebuilt
./ava link new/main.o old/math.o reversed
```

`cmp` succeeds silently. Compare `%2 = const.i32 2` with `%2 = const.i32 3` in the two callers. The result follows the interface used to compile the client.

| Executable | Client | Library | Exit status |
|---|---|---|---:|
| `original` | Old | Old | 42 |
| `relinked` | Old | New | 42 |
| `rebuilt` | New | New | 43 |
| `reversed` | New | Old | 43 |

Compare the executables first. Then find the change in the caller.

```sh
cmp original relinked
cmp rebuilt reversed
cmp -l old/main.o new/main.o
```

The first two comparisons are silent. The last one exits with status `1` and reports one difference.

```text
120   2   3
```

The instruction starts at `.text+0x34`. Its immediate operand starts three bytes later. Add the section's file offset of `0x40` and we get `0x77`, or 119. Since `cmp` counts from one, it reports byte 120.

## Supply one body as source

Build [adjust.ava](mixed/adjust.ava) as a named library. Distribute its two generated files with [math.ava](mixed/math.ava), which forwards `adjust` and defines `square`. The [client](mixed/main.ava) needs only one import.

```sh
mkdir mixed
./ava emit obj "$versions/mixed/adjust.ava" mixed/binary.o --as-library --module acme.ops --no-prelude
cp "$versions/mixed/math.ava" "$versions/mixed/main.ava" mixed/
./ava show ir mixed/main.ava --no-prelude
./ava emit obj mixed/main.ava mixed/main.o --no-prelude
./ava link mixed/main.o mixed/binary.o area
```

Look for `const.i32 36` and one call to `adjust`. On Linux, `area` returns `42`. Try replacing `const area` with `let area` in the temporary copy of `mixed/main.ava`. Inspect the IR again to find `square` and its private helper `multiply`.

Return to the repository root when you finish.

```sh
cd "$repo"
```
