# Building a Compiler

This is the companion repository for [Building a Compiler](https://arunsah.com/building-a-compiler/) by [Arun Sah](https://arunsah.com/). We build a compiler for Ava in C, from reading a source file to producing a Linux executable.

## Run a program

From the repository root on macOS or Linux, use a C17 compiler. Keep `unicode_data.h` and the `lib` directory beside `ava.c`.

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava run examples/sum-even.ava
```

The interpreter prints `42`. To see how the compiler represents the loop, run `./ava show ir examples/sum-even.ava`. Generated native executables target x86-64 Linux.

To count interpreter dispatches, try the [profiling examples](examples/profiles/README.md).

You can build the compiler and run Ava programs without Python. See [Optional tools](tools/README.md) for verification, build reuse, offline package snapshots and regenerating source files.

## Follow a lesson

Start with the [preface](https://arunsah.com/building-a-compiler/preface/) or browse the [examples](examples/README.md). Lesson 1 contains example programs. The compiler starts in Lesson 2.

Each lesson has a Git tag. For example, `git switch --detach v0.4.0` selects the finished Lesson 4 compiler. Follow that lesson’s build instructions after switching. The [checkpoint list](https://arunsah.com/building-a-compiler/first-edition/checkpoints.tsv) gives the tag and commit for each lesson.

## Licence

The compiler, libraries and original examples are [MIT licensed](LICENSE). The generated Unicode tables use data covered by the [Unicode licence](https://www.unicode.org/license.txt). The [book has separate terms](https://arunsah.com/building-a-compiler/edition#book).
