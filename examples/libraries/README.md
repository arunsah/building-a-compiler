# Finding libraries

Build with `cc ava.c -o ava` and run the commands from the repository root.

## Can two imports reach the same folder?

In [paths.ava](folders/paths.ava), `"./math"` starts beside the importing file. The bare name `"math"` starts at a directory you supply on the command line. Try the following two mappings.

```sh
./ava show modules examples/libraries/folders/paths.ava --library math=examples/libraries/folders/math
./ava show modules examples/libraries/folders/paths.ava --library math=lib/std/math
```

In the first listing the root imports module 1 twice. In the second it imports two distinct modules. Replace `show modules` with `run`. Both mappings give 25. Omitting the option produces an unknown-library diagnostic even though the local folder exists.

[Named roots](named-roots.ava) uses one exact file and one folder. The result is 42. Each command-line directory is relative to where you invoke the compiler.

```sh
./ava run examples/libraries/named-roots.ava \
    --library demo=examples/libraries/folders \
    --library numbers=lib/std/math
```

## Which name enters the caller's scope?

[std.ava](../../lib/std/std.ava) publishes the math namespace. Each program below returns 42. Replace `run` with `show names` and compare module 0.

```sh
./ava run examples/libraries/standard.ava
./ava run examples/libraries/open-std.ava
./ava run examples/libraries/open-math.ava
./ava run examples/libraries/selected.ava
```

| Program | Available names |
| --- | --- |
| [standard.ava](standard.ava) | `std` |
| [open-std.ava](open-std.ava) | `math` |
| [open-math.ava](open-math.ava) | `square`, `factorial` |
| [selected.ava](selected.ava) | `square`, `fact` |

Compare `show signatures` and `show ir` for [selected.ava](selected.ava). The compiler evaluates `fact(3)` during compilation. The runtime IR retains the call to `square`.

## Where does Ava look for its bundled libraries?

The first command finds the library beside the executable. The second explicitly chooses the directory containing `std/`. Both print 42. Parentheses keep the directory change local to each command.

```sh
(cd examples/libraries && ../../ava run standard.ava)
(cd examples/libraries && ../../ava run standard.ava --lib-root ../../lib)
```
