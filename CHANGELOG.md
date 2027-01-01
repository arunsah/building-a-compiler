# Changelog

This file records changes since the [Lesson 68 checkpoint](https://github.com/arunsah/building-a-compiler/tree/v0.68.0). For the code that goes with an earlier lesson, use the [list of lesson checkpoints](https://arunsah.com/building-a-compiler/checkpoints.tsv).

## v0.70.1

- Scalar methods cover extrema, integer overflow policies, roots, trigonometry, logarithms and exponentials. Inherent methods on nongeneric types can take trailing argument packs.
- Fixed arrays support element-wise arithmetic and reductions. `std/math` adds matrix products, broadcasting, masks, axis reductions and reusable destinations. Saved operator results retain their source borrows.
- `std/random` provides replayable sampling. A contextual entry point can use `--seed` or `AVA_SEED`. Ava functions can omit the result annotation before a contextual clause.
- `std/nn`, `std/nn/optim` and `std/diff` add training kernels, parameter storage, forward derivatives and reverse-mode matrix operations. See the [numerical examples](examples/numerical/README.md).
- Inferred integer branches and array literals choose a lossless common operand width independently of order. Integer means use 128-bit totals.
- Machine integers can convert at typed destinations when their entire type or a proven range fits. This includes constant loop bounds and simple guards on immutable values. Unsuffixed negative literals now compare as signed values against unsigned integers.
- `Result` accepts the same lazy `??` fallback as `Option`. Use `catch err` to inspect the error.
- `type_name(value)` and `type_name[T]()` return a display string without evaluating the queried expression.
- Integer formatting sizes temporary storage to the integer width. The fixed-width limit remains 4096 bits.

## v0.70.0

- Application storage grows on demand during interpretation. The initial payload target is 8 MiB and the backing ceiling defaults to 256 MiB. Specify `--arena 8MiB` to reproduce the previous fixed capacity. The independent VM default remains 64 MiB.
- Use `--memory` or `AVA_MEMORY` for one shared allowance. `ava info` reports the selected mode. Native Linux programs still obtain pages.
- `std/memory` adds `SegmentedArena` with stable grants, nested scratch storage, reset, trim and inspection. Try `examples/segments` and `examples/growth`.

## v0.69.0

- `ava run` and `ava eval` accept `--arena` and `--vm-memory`. Use `ava info` to check the effective sizes and their sources. The default 8 MiB application arena now has its own allowance outside the 64 MiB interpreter storage budget.
- Use `std/memory` decimal and binary byte constants or checked conversions such as `memory.mib(n)`. See `examples/units` and `examples/limits`.
- Inferred function bodies now see the declared integer types of constants. A division such as `4194304usize / MiB` has the same meaning inside a print call and in a typed return expression.

## v0.68.1

### Build and run

- `ava build hello.ava` writes `hello` beside the source. Use `ava build hello.ava -o greeting` to choose another path. `ava link` also accepts `-o`.
- On Linux x86-64, try `ava build hello.ava && ./hello`. The compiler now sets execute permissions according to your `umask`. You can repeat the command after each edit.
- A successful build or link can replace an existing executable with a matching ELF header. Ava writes a temporary file in the destination directory and renames it after the write succeeds. A failed build leaves the previous program in place. Use `&&` to avoid running that old copy by mistake.
- Choose a different output name if the destination is a symlink, directory or file with a different header. Object and raw binary emission still require fresh output paths.

### Inspect the compiler

- `ava --help` shows examples. Use `ava build --help` for one command or `ava --version` for the version.
- `ava info` and `ava eval` without an input show the compiler version, host, target and library directory. With an input, `ava eval --info` sends those details to standard error so standard output still contains the program’s output and result.

### Find libraries

- Ava uses the first available setting in this order — `--lib-root DIR`, `AVA_LIB_ROOT`, `$AVA_HOME/lib`, then the installation’s `lib/` directory. Empty environment variables are ignored. An incorrect nonempty override must be fixed or unset.
- The [setup walkthrough](README.md#run-a-program) covers Bash, Zsh and running Ava from a separate project directory.

## v0.68.0

[Lesson 68](https://arunsah.com/building-a-compiler/can-we-trust-the-examples-in-our-documentation/) introduced the documentation checker written in Ava. Its [original README](https://github.com/arunsah/building-a-compiler/blob/v0.68.0/README.md) uses positional output names, fresh files and a separate permission step.
