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
./ava eval examples/libraries/named-roots.ava \
    --library demo=examples/libraries/folders \
    --library numbers=lib/std/math
```

## Which name enters the caller's scope?

[std.ava](../../lib/std/std.ava) publishes the math namespace. Each program below returns 42. Replace `run` with `show names` and compare module 0.

```sh
./ava eval examples/libraries/standard.ava
./ava eval examples/libraries/open-std.ava
./ava eval examples/libraries/open-math.ava
./ava eval examples/libraries/selected.ava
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
(cd examples/libraries && ../../ava eval standard.ava)
(cd examples/libraries && ../../ava eval standard.ava --lib-root ../../lib)
```

## What decides which file is loaded?

[Logging](logging/main.ava) returns a marker. Compare 0 with 1 after enabling logging. [Feature selection](feature.ava) requires both the build option and the processor feature. The marker records which dependency was selected. Neither implementation emits POPCNT.

```sh
./ava eval examples/libraries/logging/main.ava
./ava eval examples/libraries/logging/main.ava --enable logging
./ava eval examples/libraries/feature.ava --enable logging
./ava eval examples/libraries/feature.ava --enable logging --cpu-features +popcnt
```

The expected results are 0, 1, 0 and 1. Try replacing `run` with `show modules`.

## Which names are available automatically?

[Automatic lookup](automatic/main.ava) uses a small teaching library. The explicit root keeps its min, max and clamp out of other examples. The result is 42. Add `--no-prelude` to see the unknown function diagnostic.

```sh
./ava eval examples/libraries/automatic/main.ava --lib-root examples/libraries/automatic/lib
```

## Which calls survive compilation?

[Count bits](count-bits.ava) gives 2. Both [verify](verify.ava) and [verify-const](verify-const.ava) give 42 with the default intrinsic or the sparse loop. Compare the files under internal in the module listings. Compare the calls to pop_count in the two runtime IR listings.

```sh
./ava eval examples/libraries/count-bits.ava
./ava show modules examples/libraries/verify.ava
./ava show modules examples/libraries/verify.ava --enable sparse
./ava show ir examples/libraries/verify.ava
./ava show ir examples/libraries/verify-const.ava
```
