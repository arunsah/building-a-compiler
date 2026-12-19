# Compiling Ava libraries · Lesson 22

Run these commands from the repository root. The first four sections take us through checking a handwritten interface and inspecting the IR. Native Ava library output and linking come later in the lesson.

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
