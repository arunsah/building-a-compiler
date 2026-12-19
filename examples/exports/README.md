# Calling Ava from C · Lesson 21

Run these commands from the repository root. At the end of Section 4 we can check a library and inspect its runtime IR. Native library output comes next.

## Who supplies the definition?

[caller.c](caller.c) supplies the C entry function and expects another object to supply `answer`. Compile just the caller for Linux x86-64.

```sh
cc -std=c17 -Wall -Wextra ava.c -o ava
dir=examples/exports
clang --target=x86_64-linux-gnu -ffreestanding -c "$dir/caller.c" -o caller.o
llvm-nm caller.o
```

```text
                 U answer
0000000000000000 T main
```

[provider.ava](provider.ava) contains the matching definition. It has no Ava entry point, so we tell the compiler to check it as a library.

```sh
./ava check "$dir/provider.ava" --as-library --no-prelude
./ava run "$dir/contextual.ava" --no-prelude
./ava run "$dir/square.ava" --no-prelude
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
