# Building a Compiler

This is the companion to [Building a Compiler](https://arunsah.com/building-a-compiler/) by [Arun Sah](https://arunsah.com/). We build the Ava compiler in C, then use Ava to check the examples in [the guide below](#a-short-guide-to-ava). You can run Ava programs on macOS and Linux and build native executables for Linux x86-64.

## Run a program

These instructions use the current companion compiler. See [what changed since Lesson 68](CHANGELOG.md). For a book exercise, use the tag and commands linked from that lesson. The [Lesson 68 checkpoint](https://github.com/arunsah/building-a-compiler/tree/v0.68.0) has its own README.

Use a terminal on the machine where you want to run Ava. With VS Code Remote SSH, open a terminal on the remote machine.

### 1. Check your tools

You need Git and a C17 compiler.

```sh
git --version
cc --version
```

If either command is missing, install the tools with `sudo apt update && sudo apt install git build-essential` on Ubuntu or Debian, or `xcode-select --install` on macOS.

### 2. Get the source and build the compiler

If you already have a checkout, open its directory and skip to the `cc` command.

```sh
mkdir -p "$HOME/dev"
cd "$HOME/dev"
git clone https://github.com/arunsah/building-a-compiler.git
cd building-a-compiler
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava run examples/console/hello.ava
```

You should see `Hello, World!`. You can now [start the guide](#a-short-guide-to-ava) or set up the shorter `ava` command.

### 3. Run Ava from any directory

Stay in the directory where you built `ava`. Check your shell with `echo "$SHELL"` and run **one** of the following blocks once. The first command saves the current directory in your shell’s search path. The second loads the change in this terminal.

#### Bash (common on Linux)

```sh
printf '\nexport PATH="%s:$PATH"\n' "$PWD" >> ~/.bashrc
source ~/.bashrc
```

#### Zsh (the default on macOS)

```sh
printf '\nexport PATH="%s:$PATH"\n' "$PWD" >> ~/.zshrc
source ~/.zshrc
```

Try the compiler from a new project directory.

```sh
mkdir -p "$HOME/dev/hello-ava"
cp -i examples/console/hello.ava "$HOME/dev/hello-ava/"
cd "$HOME/dev/hello-ava"
which ava
ava run hello.ava
```

`which ava` should show the executable you just built. The last command should print `Hello, World!` again. Save the first program below as `answer.ava` here and run `ava run answer.ava`. Throughout the guide, use `ava` in place of `./ava` when working outside the checkout. Paths such as `examples/` and `tools/` are relative to the repository root.

### Try the commands on Hello World

From the directory containing `hello.ava`, run one command at a time.

| Command | What you should see |
|---|---|
| `ava --version` | The compiler version, for example `Ava 0.70.1`. |
| `ava info` | Version, host, native target and library directory. |
| `ava check hello.ava` | `check ok`. The program has not run yet. |
| `ava run hello.ava` | `Hello, World!`. The program supplies the shell exit status. |
| `ava eval hello.ava` | The greeting and then `()`, the result of this `main`. |
| `ava eval --type '6 * 7'` | `i32 = 42`. No source file is needed. |
| `ava show ir hello.ava` | The instructions the interpreter executes. |
| `ava --help` | Commands, options and examples. |
| `ava build --help` | Just the build instructions. |

Try `ava eval` on its own to see the compiler settings and an example. Use `ava eval --info --type '6 * 7'` to include those settings with a calculation. The settings go to standard error so that a program reading standard output still receives only `i32 = 42`.

You can also try these tools from the repository root.

| Command | What to look for |
|---|---|
| `ava test examples/testing/math --list` | Five tests, each with a file, line and name. Remove `--list` to run them. |
| `ava bench examples/benchmarks/sequence.ava --check` | `check ok` checks the benchmark without timing it. |
| `ava verify examples/verification/digits.ava decode` | Ask the [optional verifier](tools/README.md) to check a function with Z3. |

### Should I use macOS or Linux?

On macOS, start with `ava run hello.ava`. You can work through the guide locally without starting a Linux VM. On both systems, `ava run` and `ava eval` execute Ava IR in the interpreter. Use `run` to see what the program prints and `eval` when you also want its return value.

Try `ava info`. The **host** is where you are running the compiler. The **target** is where the executable produced by `ava build` can run. On an Apple silicon Mac you will see `Darwin arm64` as the host and `x86_64-linux` as the target.

| What you want to try | Where to run it |
|---|---|
| Expressions, loops, collections or a numerical calculation | Use `ava run` or `ava eval` on either host. |
| Generated code | Use `ava show ir hello.ava` or `ava show asm hello.ava` on either host. |
| The native executable, calls to linked C code or a benchmark timing | Run on Linux x86-64. You can build there or copy the executable from macOS. |

For a deterministic calculation, use the same compiler, libraries and inputs on both machines. You should get the same answer. Files, environment variables and child processes come from the machine running the program. Try the [image batch example](examples/host-files/batch.ava) to see how [available memory](#request-storage-once-at-entry) can change the answer even on the same Linux machine.

### Build an executable

In your project directory, `ava build` writes the executable beside the source and drops the final `.ava`. Use `-o` to choose a different name or directory. To link an additional object, use a command like `ava build main.ava helper.o -o app`.

```sh
ava build hello.ava
ava build hello.ava -o greeting
```

Both commands produce Linux x86-64 executables. On **Linux x86-64**, try changing the greeting and rebuilding.

```sh
ava build hello.ava && ./hello
```

The compiler sets execute permissions according to your shell’s `umask`. A successful build replaces an existing matching ELF executable. If compilation fails, the previous executable stays in place. The `&&` keeps the shell from running that old copy by mistake.

| If you see | What to check |
|---|---|
| `hello: command not found` | Run `./hello`. A bare name is looked up on `PATH`. |
| `Permission denied` | Check `ls -l hello`. If the owner lacks execute permission, try `chmod u+x hello`. If the directory disallows execution, build on an executable filesystem. |
| `refusing to replace` | Check the destination. Use `-o` to avoid an unrelated file, directory or symbolic link. |
| `-o: No such file or directory` or `File exists` | Check `which ava`. With the book compiler, use `ava build hello.ava greeting` with a fresh name, then `chmod u+x greeting`. |

On macOS or another host, use `ava run hello.ava` to run the program locally. To see how the object file and executable differ, try `ava emit obj hello.ava hello.o` followed by `ava link hello.o -o greeting`. Pick a fresh name for the object file.

### Where Ava finds its libraries

Only the directory containing `ava` belongs on `PATH`. For most installations you can leave both environment variables unset. Run `ava info` to see the selected library directory.

Ava takes the first setting available, in this order.

1. `--lib-root DIR` for a single command.
2. `AVA_LIB_ROOT` for the directory containing `core/`, `std/`, `os/` and `arch/`.
3. `$AVA_HOME/lib` if you set `AVA_HOME` to the installation directory.
4. `lib/` beside the actual executable, or beside `bin/` for an installation with `bin/ava`.

An empty variable is ignored. A nonempty path that points to the wrong installation needs to be corrected or unset. For example, if you keep the compiler under `$HOME/ava/bin` and the libraries elsewhere, you could put the following in your shell configuration.

```sh
export AVA_HOME="$HOME/ava"
export PATH="$AVA_HOME/bin:$PATH"
export AVA_LIB_ROOT="$HOME/shared/ava/lib"
```

Try `ava info` and `ava check hello.ava`. To return to automatic discovery, run `unset AVA_LIB_ROOT AVA_HOME`. Keep project dependencies separate from the compiler installation. Use [`--library NAME=PATH`](examples/libraries/README.md) to add a named library and [`--packages DIR`](examples/packages/README.md) to choose an offline package store.

<!-- ava:guide begin -->

## A short guide to Ava

Replace `answer.ava` with one complete program at a time. Use `./ava run answer.ava` to see what it writes, `./ava eval answer.ava` to also see its return value, and `./ava check answer.ava` to check it without running it. A **diagnostic** marks a deliberate mistake. To look up an API, search this page for the type or choose a task below. Each complete program includes its imports.

| I want to… | Start here |
|---|---|
| Run a program | [First program](#your-first-program) · [Hello, World!](#hello-world) · [Try an expression](#try-an-expression) · [Commands](#commands) |
| Learn the basics | [Values and types](#values-and-types) · [Inspect a type](#inspect-a-type) · [Integer widths](#choose-an-integer-width) · [Decisions and loops](#decisions-and-loops) · [Functions](#functions) |
| Work with data | [Arrays and views](#arrays-and-views) · [Text](#text) · [Structures](#structures) · [Enums and pattern matching](#enums-and-pattern-matching) |
| Compute and train | [Scalar maths](#choose-the-calculation) · [Array operations](#multiply-and-reduce-arrays) · [Random samples](#initialise-weights-and-replay-a-run) · [Gradients](#differentiate-a-loss) |
| Choose a collection | [List](#list-and-arraylist) · [Map](#map-and-hashmap) · [Set](#set-and-hashset) · [Stack](#stack-and-arraystack) · [Queue](#queue-and-arrayqueue) · [Deque](#deque-and-arraydeque) · [Heaps](#priorityqueue-and-heappriorityqueue) · [Trees](#treemap-and-treeset) |
| Handle missing values and errors | [Option](#option-and-a-missing-value) · [Result](#return-an-error) |
| Read and write | [Console input](#console-input) · [Files](#files-and-stored-data) · [Word count](#count-words-in-a-file) · [Check a function](#check-a-function) |
| Use a library | [Borrowing](#borrowing-and-allocation) · [Collections](#collections) · [Sort and search](#sort-and-search) · [Standard library quick reference](#standard-library-quick-reference) |
| Build an abstraction | [Imports and generics](#imports-and-generic-functions) · [Traits and operators](#traits-and-operators) · [Packs and constant loops](#packs-and-constant-loops) · [Formatting](#formatting-values) |
| Solve a problem | [Stock counts](#map-and-hashmap) · [Moving average](#deque-and-arraydeque) · [Earliest appointment](#treemap-and-treeset) · [Shortest route](#find-a-route-through-a-building) · [Image filter](#smooth-a-sensor-image) · [Model scores](#score-two-observations) |
| Work with tools | [Run another program](#run-another-program) · [Measure and verify](#measure-and-verify) · [Extract examples](#take-the-examples-with-you) |

### Your first program

#### Hello, World!

<!-- ava: run id=start/greeting -->
```ava
import "std/io"

fn main() {
    io.println("Hello, World!")
}
```

**Output**

```text
Hello, World!
```

Change `World` to your name. The import makes the `io` module available. With `fn main()` you can finish without a return statement. The program exits successfully.

Now replace the line inside `main` with `io.println("Hello", "world...", "1234", 4567, 3.141)`. Run it again. You should see `Hello world... 1234 4567 3.141`. The arguments can have different types. Each must implement `Display`. `println` puts a space between arguments and adds a newline at the end.

#### Insert a value into a message

<!-- ava: run id=start/message -->
```ava
import "std/io"

fn main() {
    let name = "Ava"
    io.println("Hello, {name}!")
}
```

**Output**

```text
Hello, Ava!
```

Braces insert a value into the surrounding text.

#### Return an answer

Use `./ava eval answer.ava` for the next program.

<!-- ava: eval id=start/answer -->
```ava
fn main() -> i32 {
    return 42
}
```

**Return value**

```text
42
```

`main` is the entry point. The arrow declares its result type, a signed 32-bit integer. The program returns a number. The evaluator writes the digits. The program itself writes nothing. To use that number as a process status instead, try the following.

```sh
code=0
./ava run answer.ava || code=$?
printf 'exit status = %s\n' "$code"
```

Only `printf` writes a line. Now try the same commands with a larger number.

<!-- ava: run id=start/wide-status -->
```ava
fn main() -> i32 { 298 }
```

**Exit status**

```text
42
```

The last expression supplies the result. The shell gets the low eight bits, so 298 and 42 give the same status. `eval` prints all three digits of 298.

#### Finish without a number

<!-- ava: eval id=start/unit -->
```ava
fn main() {
    let answer = 42
}
```

**Return value**

```text
()
```

This body ends with a binding. It returns unit, written `()`, and `run` exits successfully with status zero. Put `answer` on the next line before the closing brace. The inferred result becomes `i32`. Add a semicolon after that expression to discard it.

#### Comments

<!-- ava: check id=start/comments -->
`````ava
// A line comment
````example
A longer comment can contain a shorter fence.
```ava
this is a sketch
```
````
fn main() { 42 }
`````

**Check**

```text
check ok
```

The outer comment uses four backticks. The three inside it cannot close the comment.

#### Read a diagnostic

<!-- ava: reject id=start/diagnostic at=3:5 -->
```ava
fn main() {
    let total = 42
    totla
}
```

**Diagnostic**

```text
unknown name 'totla'
```

Read the location first. Change the third line to `total`, then evaluate the program.

### Try an expression

Type `./ava eval --type '250u8.wide_add(10)'`. The shell removes the outer quotes. Each example labelled **Type and value** is one expression for this command. Use `./ava check --type '1 / 0'` to see `i32` without executing a division. Each command starts fresh. An operand ending in `.ava` names a file. Choose explicitly with `--expr` or `--file`.

#### Choose a byte

<!-- ava: eval-type id=values/width -->
```ava
42u8
```

**Type and value**

```text
u8 = 42
```

#### Wrap at 256

<!-- ava: eval-type id=values/wrap -->
```ava
250u8 + 10
```

**Type and value**

```text
u8 = 4
```

#### Keep the carry

<!-- ava: eval-type id=values/wide -->
```ava
250u8.wide_add(10)
```

**Type and value**

```text
u16 = 260
```

#### Stop at the largest byte

<!-- ava: eval-type id=values/saturation -->
```ava
250u8.saturating_add(10)
```

**Type and value**

```text
u8 = 255
```

#### Handle an overflow

<!-- ava: eval-type id=values/checked -->
```ava
250u8.checked_add(10)
```

**Type and value**

```text
Result[u8, ArithmeticError] = Result.Err(ArithmeticError.Overflow)
```

`checked_add` returns a `Result`. Use `??` to choose a fallback. For example, `250u8.checked_add(1) ?? 1` gives 251. Change the increment to 10 and the sum no longer fits in a byte, so you get 1. The same operator works for a missing [Option](#option-and-a-missing-value).

To let the caller decide, use `?` in a function that returns a compatible `Result`. It gives you the value on success and returns the error early on failure.

<!-- ava: run id=values/checked-caller -->
```ava
import "std/io"

fn add_one(n: u8) -> Result[u8, ArithmeticError] {
    let total = n.checked_add(1)?
    Result.Ok(total)
}

fn main() {
    io.println(add_one(250) ?? 1)
    io.println(add_one(255) ?? 1)
}
```

**Output**

```text
251
1
```

#### Print a Result without unwrapping it

<!-- ava: run id=values/print-result -->
```ava
import "std/io"
import "std/fmt" { debug }

fn main() {
    io.println(debug(250u8.checked_add(1)))
    io.println(debug(u4096.MAX.checked_add(1)))
}
```

**Output**

```text
Result.Ok(251)
Result.Err(ArithmeticError.Overflow)
```

Use `debug` to see the variant and its payload. The following forms choose what happens next.

| Expression | When the value is absent or the operation fails |
|---|---|
| `option ?? 1` | Use 1 for `None`. |
| `option ?? { return 0 }` | Leave the function on `None`. |
| `result ?? 1` | Use 1 for `Err`. |
| `result ?? { return }` | Leave a unit function on `Err`. |
| `result catch _ { 1 }` | Discard the error and use 1. |
| `result catch err { ... }` | Bind the error to `err` for the handler. |
| `result?` | Return the error to the caller. The enclosing function needs a compatible result type. |

The fallback runs only on `None` or `Err`. Use `catch err` when the reason matters. In a command-line program, `?? { return 1 }` in an `i32` main signals failure to the shell.

<!-- ava: run id=values/early-return -->
```ava
import "std/io" *

fn main() {
    let a = 250u8.checked_add(1) ?? { return }
    println(a)
    let b = 250u8.checked_add(10) ?? { return }
    println(b)
}
```

**Output**

```text
251
```

The second addition fails and returns from `main` before the second print. On the original v0.70.0 checkpoint, use `catch _ { return }` for this case.

#### Infer a floating type

<!-- ava: eval-type id=values/float -->
```ava
1.5 * 2.0
```

**Type and value**

```text
f32 = 3.0
```

Try `./ava eval --type 'f32.MAX'` for the largest finite `f32`. The exact maximum of `f16` is 65504. Its short decimal spelling, `65500.0`, rounds back to that same half-precision value. Try `./ava eval --type 'f16.MAX as f32'` to see `65504.0`.

#### Keep a wide product

<!-- ava: eval-type id=values/large -->
```ava
(1u128 << 50) * (1u128 << 50)
```

**Type and value**

```text
UInt[128usize] = 1267650600228229401496703205376
```

`UInt[128usize]` is the full spelling of `u128`. Try `./ava eval --type "Option.None"`. The missing element type is ambiguous. Give it explicitly with `Option[i32].None`.

#### Choose an integer width

The short names use `i` for signed and `u` for unsigned, followed by 8, 16, 32, 64, 128, 256, 512, 1024, 2048 or 4096. For other multiples of 64 through 4096, write the width in brackets, as in `UInt[192]` or `Int[320]`.

<!-- ava: run id=values/wide-arithmetic -->
```ava
import "std/io"

fn main() {
    let big: u4096 = 0x10000000000000000
    io.println(size_of[u4096](), big * 2 + 1)
}
```

**Output**

```text
512 36893488147419103233
```

The first number is the storage size in bytes. The second is twice 2 to the power of 64, plus one. Arithmetic stays at the chosen width. Try `./ava eval --type 'u4096.MAX.checked_add(1)'` to see the overflow reported. A double-width result would require 8192 bits, beyond the supported limit.

The limit applies to signed and unsigned integers. A short literal in a `u4096` still occupies 512 bytes. Use `size_of[UInt[192]]()` to check another width. It gives 24. These integers have fixed storage and do not grow as you calculate.

For numbers written as text, `u256.parse("FF", 16)` returns a `Result` containing 255. The supported bases are 2, 8, 10 and 16. Base64 encodes a sequence of bytes. Decoding those bytes and choosing their byte order are separate steps from parsing an integer.

#### Ask for the shape

<!-- ava: eval-type id=tools/type -->
```ava
[[1, 2], [3, 4]].shape()
```

**Type and value**

```text
[2]usize = [2, 2]
```

### Values and types

#### Calculate a constant

<!-- ava: eval id=values/constant -->
```ava
fn sum(n: i32) -> i32 {
    var total = 0
    for i in 1..=n { total += i }
    total
}

const LIMIT = sum(6)

fn main() { LIMIT * 2 }
```

**Return value**

```text
42
```

`const` requires a value during compilation. Change 6 to 7 and predict the new total. The same function can process a runtime input.

#### Bind, shadow and update

<!-- ava: eval id=values/bindings -->
```ava
fn main() {
    let step = 2
    var count = 10
    {
        let step = 3
        count *= step
    }
    count + step
}
```

**Return value**

```text
32
```

The inner `step` hides the outer one until the block ends. The update to `count` survives the block.

<!-- ava: reject id=bindings/immutable at=3:5 -->
```ava
fn main() {
    let n = 41
    n += 1
    n
}
```

**Diagnostic**

```text
cannot assign to immutable binding 'n'
```

Look for the assignment and the original binding. Use `var n = 41` to permit updates.

#### Inspect a type

<!-- ava: run id=values/type-name -->
```ava
import "std/io"

fn label[T](value: T) -> str { type_name[T]() }

fn main() {
    let image: [480, 640, 3]u8 = 0
    io.println(type_name(image), size_of[[480, 640, 3]u8]())
    io.println(label(42), type_name(1..4))
}
```

**Output**

```text
[480, 640, 3]u8 921600
i32 Range[usize]
```

`type_name(expression)` checks the expression without evaluating it or copying its value. `type_name[T]()` asks directly about a type. Both return a `str` for display. Use the result for diagnostics, since aliases and generic arguments can appear in their expanded form. An ordinary function such as `label` still evaluates its arguments.

#### Combine integer types

<!-- ava: run id=values/join -->
```ava
import "std/io"

fn main() {
    let a: u8 = 200
    let b: i32 = 200
    let x = if true { b } else { a }
    let y = if false { a } else { b }
    io.println(type_name(x), x+x, type_name(y), y+y)
    io.println(type_name([a,b]), type_name([b,a]))
    let bytes: [2]u8 = [a,b]
    io.println(bytes[1])
}
```

**Output**

```text
i32 400 i32 400
[2]i32 [2]i32
200
```

When one integer type can hold the entire other type, Ava can use the wider type in either order. Here every byte fits in an `i32`. The last declaration explicitly asks for bytes, so Ava checks that the immutable value of `b` fits. Change it to 300 and only that declaration fails. For mixed signed and unsigned values with no clear common operand type, choose a safe destination explicitly.

#### Give a type another name

<!-- ava: run id=values/type-alias -->
```ava
import "std/io"

type Byte = u8
type Row = [3]Byte

fn main() {
    let x: Byte = 42
    let y: u8 = x
    let row: Row = [1, 2, 3]
    io.println(y, row[2])
}
```

**Output**

```text
42 3
```

`Byte` and `u8` name the same type. Assigning `x` to `y` needs no conversion.

#### Choose a numeric type

| Task | Types |
|---|---|
| Signed arithmetic | `i8`, `i16`, `i32`, `i64`, `i128` |
| Unsigned counts and bit patterns | `u8`, `u16`, `u32`, `u64`, `u128` |
| Array lengths and signed strides | `usize`, `isize` |
| Floating-point calculations | `f32` by default, `f64` for more precision |

<!-- ava: eval id=values/precision -->
```ava
fn main() {
    let small: f32 = 16777217.0
    let large: f64 = 16777217.0
    (large as i32) - (small as i32)
}
```

**Return value**

```text
1
```

The value lies halfway between two consecutive f32 values and rounds to 16777216. The f64 value is exact. Try 16777218 instead.

<!-- ava: eval id=values/sign -->
```ava
fn main() {
    let delta: isize = (255u8 as i8) as isize
    (43 + delta) as i32
}
```

**Return value**

```text
42
```

The eight bits of 255 represent −1 as an i8. The conversion to the wider signed type preserves −1.

#### Skip a calculation

<!-- ava: eval id=values/short-circuit -->
```ava
fn usable(n: i32) -> bool {
    n != 0 and 84 / n == 42
}

fn main() {
    if not usable(0) and usable(2) { 42 } else { 0 }
}
```

**Return value**

```text
42
```

`and` stops on false. `or` stops on true. Reversing the two conditions in `usable` would attempt division by zero.

<!-- ava: eval id=values/precedence -->
```ava
fn main() {
    let a = 2 + 3 * 4
    let b = (2 + 3) * 4
    b - a
}
```

**Return value**

```text
6
```

Multiplication takes precedence. Parentheses change which operation runs first.

#### Count changed flags

Compare two bytes of device flags.

<!-- ava: run id=values/mask -->
```ava
import "std/io"
import "std/bits"

fn main() {
    let before = 0b0011u8
    let after = 0b0101u8
    io.println(bits.pop_count(after), bits.hamming_distance(before, after))
}
```

**Output**

```text
2 2
```

Two flags are set in the new byte. One flag turned off and another turned on, so two positions changed.

### Decisions and loops

#### Choose a value

<!-- ava: eval id=flow/maximum -->
```ava
fn main() {
    let a = 19
    let b = 23
    let larger = if a > b { a } else { b }
    larger
}
```

**Return value**

```text
23
```

Both branches supply the same type. Try equal inputs.

#### Repeat while a condition holds

<!-- ava: eval id=flow/countdown -->
```ava
fn main() {
    var n = 3
    var total = 0
    while n > 0 {
        total += n
        n -= 1
    }
    total
}
```

**Return value**

```text
6
```

Start at zero and the body never runs.

#### Search until you have an answer

<!-- ava: eval id=flow/search -->
```ava
fn main() {
    let scores = [9, 42, 7]
    var i: usize = 0
    let found = loop {
        if i == scores.len() { break -1 }
        if scores[i] == 42 { break (i as i32) }
        i += 1
    }
    found
}
```

**Return value**

```text
1
```

Indices start at zero. Change 42 in the array to 43. The length check lets us leave the loop before indexing past the end.

#### Choose the endpoint

<!-- ava: eval id=flow/range -->
```ava
fn main() {
    var total = 0
    for n in 1..4 { total += n }
    for n in 1..=4 { total += n }
    total
}
```

**Return value**

```text
16
```

The first range excludes 4 and adds 6. The second includes 4 and adds 10. Try `./ava check --type '1..4'`. Both ranges yield `usize`. A negative literal endpoint changes the default to `i32`, as in `-2..=2`. The accumulator stays `i32`. Each loop has constant endpoints, so the compiler can prove that every item fits the accumulator type. The addition itself still uses `i32` arithmetic.

A byte can take every value from `0..256`. Change the range to `0..=256` and the last value no longer fits. For dynamic bounds use a checked conversion such as `u8.try_from(n)`.

<!-- ava: eval id=flow/reverse -->
```ava
fn main() {
    var digits = 0
    for n in (1..7).step_by(2).reversed() {
        digits = digits * 10 + (n as i32)
    }
    digits
}
```

**Return value**

```text
531
```

Select 1, 3 and 5 first. Reversing the selected sequence begins at 5.

<!-- ava: eval id=flow/open -->
```ava
fn main() {
    let scores = [3, 19, 23, 7]
    var sum = 0
    for score in &scores[1..] {
        if score == 7 { break }
        sum += score
    }
    sum
}
```

**Return value**

```text
42
```

The array supplies the missing endpoint of the view. A range iterated on its own needs an endpoint. Use `loop` for a search whose end is unknown.

#### Leave a nested loop

<!-- ava: eval id=flow/labels -->
```ava
fn main() {
    var seen = 0
    outer: for row in 0..3 {
        for col in 0..3 {
            if row == 1 { continue :outer }
            if row == 2 and col == 1 { break :outer }
            seen += 1
        }
    }
    seen
}
```

**Return value**

```text
4
```

Three cells contribute in row zero, none in row one and one in row two.

#### Let the first comparison type the cursor

<!-- ava: eval id=integers/counter -->
```ava
fn main() -> i32 {
    let xs = [10, 12, 20]
    var i = 0
    var sum = 0
    while i < xs.len() {
        sum += xs[i]
        i += 1
    }
    sum
}
```

**Return value**

```text
42
```

Both variables start at zero. The first comparison chooses `usize` for `i`. The sum stays `i32`. If you update the cursor first, declare it as `var i: usize = 0`.

#### Keep arithmetic wide enough

<!-- ava: eval id=integers/return -->
```ava
fn read() -> u8 { 250 }

fn main() -> i32 {
    let x: u16 = read()
    (x + 20) as i32
}
```

**Return value**

```text
270
```

Every byte fits in a `u16`. Moving the addition inside `read` makes it wrap to 14 before the caller sees it.

#### Can every source value fit?

<!-- ava: run id=integers/signed-conversion -->
```ava
import "std/io"

fn main() {
    let pixel: u8 = 255
    let signed: i16 = pixel
    let delta: i8 = -1
    let offset: i16 = delta
    io.println(signed + offset)
    io.println(u8.try_from(offset) catch _ { 0 })
}
```

**Output**

```text
254
0
```

Every `u8` and every `i8` fits in an `i16`. In the other direction, `u8.try_from(offset)` checks the actual value. Here −1 cannot fit, so the handler supplies 0. Choose a fallback only when it makes sense for your data.

#### Compare signed and unsigned values

<!-- ava: eval id=integers/order -->
```ava
fn main() -> i32 {
    let offset = -1i32
    if offset < 0u64 { return 42 }
    0
}
```

**Return value**

```text
42
```

A negative signed integer precedes every unsigned integer. Both `./ava eval --type '-1i32 < 1u32'` and `./ava eval --type '-1 < 1u32'` give `true`. Assigning `-1` to a `u8` is an error. Use `u8.MAX` when you mean 255.

#### Combine signed and unsigned numbers

<!-- ava: run id=integers/mixed -->
```ava
import "std/io"

fn channel(n: i32) -> u8 {
    if n < 0 or n > 255 { return 0 }
    n
}

fn main() {
    let offset: i32 = -10
    let count: u32 = 100
    let sum: i64 = offset + count
    io.println(sum, offset + 20u8, channel(255), channel(256))
}
```

**Output**

```text
90 10 255 0
```

For ordinary machine integers, Ava uses the operand type that can represent the other type in full. Every `u8` fits in `i32`. Neither `i32` nor `u32` contains the other, so the explicit `i64` destination selects a width for the sum. Without it the compiler asks you to resolve the mismatch. Two `u8` operands still add at byte width.

A literal, an immutable binding with a known value, a bounded range or a simple guard on an immutable integer can justify a conversion where the destination is known. The guard in `channel` leaves only 0 through 255. Mutable variables can change, so use `try_from` if their declared type is too wide.

### Functions

#### Pass two values

<!-- ava: eval id=functions/add -->
```ava
fn add(a: i32, b: i32) -> i32 { a + b }

fn main() { add(19, 23) }
```

**Return value**

```text
42
```

#### Name an argument and accept a default

<!-- ava: eval id=functions/default -->
```ava
fn affine(value: i32, scale: i32 = 2, offset: i32 = 0) -> i32 {
    value * scale + offset
}

fn main() { affine(offset = 4, value = 19) }
```

**Return value**

```text
42
```

The labels select the arguments. Omitting `scale` supplies 2.

#### Return early and still clean up

<!-- ava: eval id=functions/early -->
```ava
fn add(n: &mut i32, skip: bool) -> void {
    defer { n += 1 }
    if skip { return }
    n += 40
}

fn main() {
    var n = 0
    add(n, true)
    add(n, false)
    n
}
```

**Return value**

```text
42
```

The mutable reference updates the caller’s variable. The deferred increment runs on both exits. Write `return;` if another statement follows in the same block.

#### Continue an expression on another line

<!-- ava: eval id=functions/multiline -->
```ava
fn bump(n: &mut i32) -> void { n += 1 }

fn advance(n: &mut i32) -> void {
    return
        bump(n)
}

fn main() {
    var n = 41
    advance(n)
    n
}
```

**Return value**

```text
42
```

A newline leaves the call attached to `return`. The call runs and produces unit.

#### Return two values

<!-- ava: eval id=functions/tuple -->
```ava
fn split(n: i32) -> (i32, i32) { (n / 10, n % 10) }

fn main() {
    let (tens, ones) = split(42)
    tens + ones
}
```

**Return value**

```text
6
```

The function returns a tuple. The binding gives each component a name.

#### Pass a function as a value

<!-- ava: eval id=functions/indirect -->
```ava
fn twice(n: i32) -> i32 { n * 2 }

fn apply(f: fn(i32) -> i32, x: i32) -> i32 { f(x) }

fn main() { apply(twice, 21) }
```

**Return value**

```text
42
```

The parameter type describes what can be called. Pass another function with the same signature.

#### Find the busiest day

<!-- ava: eval id=apps/activity -->
```ava
fn main() {
    let visits = [7, 23, 19, 11]
    var peak = 0
    for n in visits {
        if n > peak { peak = n }
    }
    peak
}
```

**Return value**

```text
23
```

Swap 23 for 10. There are still four days, and the new maximum is 19.

#### Remember a running total

<!-- ava: eval id=closures/counter -->
```ava
fn main() -> i32 {
    var total = 5
    var inc = fn(x: i32) {
        total += x
        total
    }
    let a = inc(10)
    let b = inc(7)
    a + b + total
}
```

**Return value**

```text
42
```

The closure updates its own saved integer. The two calls return 15 and 22. The outer total is still 5, so the sum is 42.

#### Give away a ticket once

<!-- ava: reject id=closures/once at=8:17 -->
```ava
@move_only
struct Ticket { id: i32 }

fn main() -> i32 {
    let ticket = Ticket { id = 42 }
    let deliver = fn() { ticket }
    let received = deliver()
    let again = deliver()
    received.id + again.id
}
```

**Diagnostic**

```text
value 'deliver' is used after being moved
```

Remove the second call and return `received.id`. The first call moved the ticket out of the closure.

### Arrays and views

<!-- ava: eval id=arrays/column -->
```ava
fn main() -> i32 {
    let data: [2, 3]i32 = [[1, 19, 3], [4, 23, 6]]
    let column = &data[.., 1]
    var total = 0
    for n in column { total += n }
    total + (column.get(2) ?? 0)
}
```

**Return value**

```text
42
```

`data[0, 1]` reads 19. The view selects column 1 from both rows without copying the matrix. `get` returns an `Option`. Index 2 is outside this two-element view, so `Option.None` selects the fallback after `??`. Change `column.get(2)` to `column.get(0)` and the result becomes 61.

#### Infer length from the elements

<!-- ava: eval id=arrays/literal -->
```ava
fn main() -> i32 {
    let scores = [19, 23]
    scores[0] + scores[1]
}
```

**Return value**

```text
42
```

The type is `[2]i32`. Change one score and observe the sum.

#### Evaluate a fill once

<!-- ava: eval id=arrays/fill -->
```ava
fn main() -> i32 {
    var n = 41
    let m: [2, 3]i32 = { n += 1; n }
    m[1, 2]
}
```

**Return value**

```text
42
```

All six elements receive 42. The expression runs once.

#### Keep the shape of an empty array

<!-- ava: eval id=arrays/empty -->
```ava
fn main() -> i32 {
    let m: [0, 3]i32 = 0
    m.shape()[1] as i32
}
```

**Return value**

```text
3
```

#### Use a coordinate vector

<!-- ava: eval id=arrays/coordinates -->
```ava
fn main() -> i32 {
    let m = [[0, 0], [21, 0]]
    let at: [2]usize = [1, 0]
    m[at] + m[1, 0]
}
```

**Return value**

```text
42
```

#### Ask before indexing

<!-- ava: eval id=arrays/get -->
```ava
fn main() -> i32 {
    let scores = [19, 23]
    scores.get(2) ?? 42
}
```

**Return value**

```text
42
```

`get` returns an `Option`. A direct subscript must be in bounds.

#### Diagnose a transposed shape

<!-- ava: reject id=arrays/shape at=3:24 -->
```ava
fn main() -> i32 {
    let m: [2, 3]i32 = 0
    let n: [3, 2]i32 = m
    n[0, 0]
}
```

**Diagnostic**

```text
expected '[3, 2]i32' as the initialiser, found '[2, 3]i32'
```

Equal storage sizes do not make the dimensions interchangeable.

#### Choose open endpoints

<!-- ava: eval id=views/selection -->
```ava
fn main() -> i32 {
    let a = [19, 23, 7]
    let left = &a[..2]
    let empty = &a[3..]
    left[0] + left[1] + empty.len() as i32
}
```

**Return value**

```text
42
```

#### Change one column

<!-- ava: eval id=views/column -->
```ava
fn main() -> i32 {
    var m = [[1, 19], [2, 20]]
    let column = &mut m[.., 1]
    column[1] += 3
    m[0, 1] + m[1, 1]
}
```

**Return value**

```text
42
```

The view writes through to the matrix. Its last use comes before we read the matrix again.

#### Walk rows backwards and skip columns

<!-- ava: eval id=views/reverse -->
```ava
fn main() -> i32 {
    let m = [[1, 2, 3], [4, 5, 42]]
    let tile = &m[.., ..].reversed(axis = 0).step_by(2, axis = 1)
    tile[0, 1]
}
```

**Return value**

```text
42
```

#### Require contiguous storage

<!-- ava: eval id=views/flatten -->
```ava
fn measure(tile: &[?, ?]u8, check: bool) -> usize {
    if check {
        tile.check_contiguous() catch _ { return 0 };
    } else {
        if not tile.is_contiguous() { return 0 }
    }
    let flat = &tile.flat()
    flat.len()
}

fn main() -> i32 {
    let m: [2, 3]u8 = 0
    let n = measure(m, true) + measure(m, false)
    let gap = measure(m[.., ..2], true) + measure(m[.., ..2], false)
    (30 + n + gap) as i32
}
```

**Return value**

```text
42
```

The full matrix contributes six elements twice. Both checks refuse the cropped matrix.

#### Check two lengths before a call

<!-- ava: eval id=views/checked -->
```ava
fn join(a: &[n?]i32, b: &[n?]i32) -> i32 { n as i32 }
fn attempt(a: &[?]i32, b: &[?]i32) -> i32 {
    join.checked(a, b) catch _ { 42 }
}

fn main() -> i32 {
    let a = [19, 23]
    let b = [1]
    attempt(a, b)
}
```

**Return value**

```text
42
```

The repeated dimension name requires equal lengths. A checked call lets the caller recover.

#### Look left without wrapping

<!-- ava: eval id=integers/lookup -->
```ava
fn main() -> i32 {
    let row = [10, 20, 30]
    let x: i32 = 0
    row.get(x - 1) ?? 42
}
```

**Return value**

```text
42
```

Use a signed coordinate before subtracting. Change `x` to 2 to find 20. Use `get(y, x)` to check both axes of a matrix.

#### When does a signed subscript fail?

<!-- ava: reject id=integers/index at=4:9 -->
```ava
fn main() -> i32 {
    let row = [10, 20, 30]
    let i: i32 = -1
    row[i]
}
```

**Diagnostic**

```text
expected 'usize' as an array index, found 'i32'
```

Change −1 to 0 and the immutable index is known to fit `usize`. Bounds checks still apply. Use `row.get(i)` for a possible miss. If every position is nonnegative by construction, choose an unsigned cursor such as `usize` or `u16`.

#### Multiply a row by a column

<!-- ava: eval id=apps/matrix -->
```ava
fn product[const P: usize, const Q: usize, const N: usize](
    a: &[P, Q]i32, b: &[Q, N]i32
) -> [P, N]i32 {
    var c: [P, N]i32 = 0
    for i in 0usize..P {
        for j in 0usize..N {
            for k in 0usize..Q { c[i, j] += a[i, k] * b[k, j] }
        }
    }
    c
}

fn main() -> i32 {
    let a = [[1, 2, 3]]
    let b = [[2], [5], [10]]
    let c = product(a, b)
    c[0, 0]
}
```

**Return value**

```text
42
```

Each result cell is a dot product. Both inputs must agree on `Q`. Delete the last row of `b` to see the check.

#### Check both ends of a row

<!-- ava: run id=arrays/preview -->
```ava
import "std/io"

fn main() {
    var row: [1000]i32 = 0
    row[0] = 11
    row[999] = 99
    io.println(row)
}
```

**Output**

```text
[11, 0, ..., 0, 99]
```

The marker stands for omitted elements. Defaults share a visit budget across the dimensions. To inspect a borrowed view, pass `line(view)`, `matrix(view)` or `volume(view)` from `std/fmt`.

#### Ask for every element

<!-- ava: run id=arrays/full -->
```ava
import "std/io"
import "std/fmt" { full, preview, PreviewOptions }

fn main() {
    let values = [1, 2, 3, 4, 5, 6]
    let policy = PreviewOptions { edge = 1 }
    io.println(preview(values, policy))
    io.println(full(values))
}
```

**Output**

```text
[1, ..., 6]
[1, 2, 3, 4, 5, 6]
```

The policy belongs to this presentation. `full` can generate a great deal of output.

#### Allocate an array with a runtime length

Use `std/array` when you know the size only after reading the arguments. The first counter is reserved. Each argument adds another counter.

<!-- ava: run id=arrays/runtime -->
```ava
import "std/io"
import "std/array"
import "std/process" { Arguments }
import "std/memory" { AppAllocator }

fn main(args: &Arguments) -> i32 with (allocator: &mut AppAllocator) {
    let n = args.len() + 1
    var counts = array.filled([n], 0) catch _ { return 1 }
    counts[n - 1] = 4
    io.println(counts.len(), counts[n - 1])
    0
}
```

**Output**

```text
1 4
```

Slot zero is the default counter. With no arguments it is the only one. Try `./ava run answer.ava -- red blue` to get `3 4`.

#### Smooth a sensor image

Average each cell with its horizontal and vertical neighbours. At the edges count only samples inside the image.

<!-- ava: run id=apps/image -->
```ava
import "std/io"

fn main() {
    let pixels = [[10, 20, 30], [40, 50, 60], [70, 80, 90]]
    let offsets = [(0, 0), (-1, 0), (1, 0), (0, -1), (0, 1)]
    var out: [3, 3]i32 = 0
    for row in 0..3 {
        for col in 0..3 {
            var total = 0
            var count = 0
            for step in offsets {
                let y = (row as i32) + step.0
                let x = (col as i32) + step.1
                let sample = pixels.get(y, x) ?? { continue }
                total += sample
                count += 1
            }
            out[row, col] = total / count
        }
    }
    io.println(out)
}
```

**Output**

```text
[[23, 27, 36], [42, 50, 57], [63, 72, 76]]
```

At the top left we have 10, 20 and 40. Integer division gives 23. Including the centre guarantees a nonzero count. A separate output array keeps later cells from reading earlier averages.

#### Score two observations

Each row has three measurements. Each column of weights produces one score. Add one bias per output column.

<!-- ava: run id=numeric/scores -->
```ava
import "std/io"
import "std/numeric"

fn main() -> i32 {
    let x = [[1.0, 2.0, 3.0], [4.0, 5.0, 6.0]]
    let weights = [[1.0, 0.0], [0.0, 1.0], [1.0, 1.0]]
    var product: [2, 2]f32 = 0.0
    var scores: [2, 2]f32 = 0.0
    let bias = [2.0, 4.0]
    numeric.matmul_into(x, weights, product)
    numeric.add_axis_into(product, bias, axis = 1, out = scores) catch _ { return 1 }
    io.println(scores)
    0
}
```

**Output**

```text
[[6.0, 9.0], [12.0, 15.0]]
```

The first score is `1 + 3 + 2`. Change `axis` to 0 and predict which scores change. The result still has the correct shape.

### Numerical programming

#### Choose the calculation

<!-- ava: run id=math/scalars -->
```ava
import "std/io"
import "std/math"

fn main() {
    let a = 2.0.pow(3.0)
    io.println(a, a.max(1.0, 9.0), f32.min(a, 5.0, 7.0))
    io.println(math.max(2, 4, 3, 1), 3.0.hypot(4.0))
    io.println((-5).div_floor(2), (-5).div_ceil(2), 2.5.round())
}
```

**Output**

```text
8.0 9.0 5.0
4 5.0
-3 -2 2.0
```

You can leave out the math import when using just methods. In a call such as `a.max(b, c)`, all three values participate equally. A stored method such as `let choose: fn(i32, i32) -> i32 = i32.max` uses the two required arguments.

| Task | Try this |
|---|---|
| Integer powers | `2i8.pow(7)` wraps to −128. `checked_pow` returns a Result. `saturating_pow` gives 127. The exponent is a nonnegative `usize`. |
| Signed magnitude | `i8.MIN.unsigned_abs()` gives 128u8. Ordinary `abs()` diagnoses the unrepresentable signed answer. Use `checked_abs`, `wrapping_abs` or `saturating_abs` to choose a policy. |
| Divide and count | `17usize.div_ceil(8)` gives 3 groups. `12u32.gcd(18)` gives 6. `checked_lcm` reports overflow. |
| Limit a value | `x.clamp(low, high)` assumes ordered bounds. Floating extrema propagate NaN. For equal zeros the minimum takes −0 and the maximum takes +0. |
| Work near zero | Use `x.expm1()` for eˣ − 1 and `x.log1p()` for ln(1 + x). `log()` and `ln()` are natural logarithms. |
| Angles and rounding | `sin`, `cos` and `tan` take radians. Try `f64.PI.cos()`. Choose `trunc`, `floor`, `ceil` or `round` (nearest, ties to even). |

The elementary functions work on `f16`, `bf16`, `f32` and `f64`. The default stays `f32`. The portable implementation uses binary64 internally for roots, exponentials, logarithms and angles. Treat the result as an approximation. For instance, the stored approximation to π has a small nonzero sine.

#### Multiply and reduce arrays

<!-- ava: run id=math/arrays -->
```ava
import "std/io"
import "std/math"

fn main() {
    let x = [[1.0, 2.0], [3.0, 4.0]]
    let w = [[1.0], [2.0]]
    let y = math.matmul(x, w)
    io.println(y[0, 0], y[1, 0], (x * x).sum())
    io.println(x.min(), x.max(), x.mean(), math.sum(x[.., 1]))
    let pixels = [255u8, 255, 0, 1]
    io.println(pixels.sum(), type_name(pixels.sum()))
}
```

**Output**

```text
5.0 11.0 30.0
1.0 4.0 2.5 6.0
511 u64
```

The two rows give 1 × 1 + 2 × 2 and 3 × 1 + 4 × 2. The product `x * x` squares each element. Matching fixed arrays also support `+`, `-` and `/`. Equality still compares the complete values. For square transforms, `import "std/math" { matrix, MatrixProduct }` enables `matrix(a) × matrix(b)`.

A fixed array sums in logical order across every axis. Half and bfloat inputs accumulate in `f32`. Machine integers accumulate in `i64` or `u64` with fixed-width arithmetic. Machine integer means accumulate exactly in `i128` or `u128`, then divide in `f64`. Reshaping the same elements leaves the mean unchanged. Use nonempty arrays for extrema and means. For a rank-one `f32` view, `math.sum(line)` returns `f32` and `math.mean(line)` returns `Option[f32]` because the view can be empty. Pass a strided column with `math.sum(x[.., 1])`.

Try `let v = [16777216.0, 1.0, -16777216.0, 1.0]`. Both `math.sum(v)` and `math.sum(v, .Pairwise)` give 1.0. The intermediate additions round. `math.sum(v, .Compensated)` keeps a correction and gives 2.0. `math.sum64(v)` widens before adding and returns 2.0 as an f64.

For large inputs, reuse a destination with `math.matmul_into(x, w, out)`. Use `math.matmul_half_into` for f16 inputs and an f32 destination. The [tensor example](examples/numerical/tensor.ava) broadcasts channel weights, forms a mask and sums two axes through a stepped view. The [expression example](examples/numerical/expression.ava) computes `(expr(a) - mean) / scale` in a single pass with `eval_into`, `sum` or an allocating `eval`.

#### Initialise weights and replay a run

<!-- ava: run id=math/stream -->
```ava
import "std/io"
import "std/random" { Rng, Sample }

fn main() {
    var rng = Rng.new(seed = 42)
    var weights: [2, 2]f32 = 0.0
    weights.normal(mean = 0.0, std = 0.01) with (rng = rng)
    io.println(rng.seed(), rng.count(), weights[1, 1])
}
```

**Output**

```text
42 4 0.011995026
```

A scalar initializer repeats one value. The fill draws one sample per coordinate, last axis first. `rng.unit()` draws in [0, 1), `rng.below(10)` returns an integer from 0 through 9, and `rng.normal()` draws a standard normal. Use `rng.derive("dropout")` to separate dropout from initialisation. These streams are for simulation.

<!-- ava: run id=math/replay -->
```ava
import "std/io"
import "std/random" as random

fn main() {
    var rng = random.Rng.new(42)
    let saved = random.snapshot(rng)
    let first = rng.next()
    var replay = random.resume(saved) catch _ { return }
    io.println(first, replay.next())
}
```

**Output**

```text
2632642643 2632642643
```

The snapshot stores the seed, position and algorithm version. Resuming an unsupported version returns an error. The [stream example](examples/numerical/streams.ava) replays samples into a different array.

To set a seed at launch, import `Rng` from `"std/random/launch"`, keep `Sample` from `"std/random"`, and declare `fn main() with (rng: &mut Rng)`. Omit the local generator and the explicit `with` on the fill. The launcher creates one stream. `--seed` on run or eval overrides `AVA_SEED`. An unset seed requests fresh bytes from the operating system. An explicit `Rng.new` always uses its own seed. Both seed inputs require decimal digits in the `u64` range.

If your application already takes an allocator, use `fn main(ctx: &Context) -> i32 with (allocator: &mut AppAllocator)` and create a stream with `var rng = random.application(ctx) catch _ { return 1 }`. The [allocator example](examples/numerical/launch.ava) shows the imports and passes both contexts to an allocating operation.

```sh
./ava run examples/numerical/default.ava --seed 42
AVA_SEED=42 ./ava run examples/numerical/default.ava
```

#### Differentiate a loss

<!-- ava: run id=math/loss -->
```ava
import "std/io"
import "std/nn"

fn main() -> i32 {
    let scores = [1000.0, 1000.0, -1000.0]
    var gradient: [3]f32 = 0.0
    let loss = nn.cross_entropy(scores, 2) catch _ { return 1 }
    nn.cross_entropy_grad_into(scores, 2, gradient) catch _ { return 2 }
    io.println(loss, gradient[0], gradient[1], gradient[2])
    0
}
```

**Output**

```text
2000.6931 0.5 0.5 -1.0
```

Pass the raw scores and the zero-based correct class. The calculation subtracts the largest score before exponentiation. Class 2 is very unlikely. Its negative gradient tells us that increasing its score would lower the loss.

The [stability example](examples/numerical/stability.ava) checks a small derivative with a large incoming gradient. At 10, `f32` rounds tanh to 1. Computing the slope from that rounded value would give zero. The manual derivative and both scalar differentiation modes preserve the slope. A log input at or below zero gives a NaN gradient. Check that the loss and gradients are finite before updating parameters.

Use `nn.relu(x)` for a forward value and `nn.relu_grad(x, upstream)` for its contribution to the gradient. At zero we choose slope zero. The [tape](examples/numerical/tape.ava) automates a matrix backward pass. The [training program](examples/numerical/fit.ava) fits a line with Adam. The [nested model](examples/numerical/model.ava) trains two layers with a shared weight. Run `./ava run examples/numerical/fit.ava` and compare the first and last losses. The [numerical examples](examples/numerical/README.md) cover shared weights, masking, mixed precision and failure handling.

### Text

<!-- ava: eval id=text/utf8 -->
```ava
fn main() -> i32 {
    let word = "Aé😀"
    if word.char_at(1) == Option.Some('é') {
        word.byte_len() as i32
    } else {
        0
    }
}
```

**Return value**

```text
7
```

Double quotes enclose text. Single quotes enclose a Unicode scalar. The three scalars occupy one, two and four UTF-8 bytes respectively. Use `word.chars()` to iterate over scalars or `word.as_bytes()` for bytes.

#### Count bytes

<!-- ava: eval id=text/byte-count -->
```ava
fn main() { "café".byte_len() as i32 }
```

**Return value**

```text
5
```

The final scalar occupies two bytes.

#### Count Unicode scalars

<!-- ava: eval id=text/scalars -->
```ava
fn main() {
    var count = 0
    for ch in "Aλ字😀".chars() { count += 1 }
    count
}
```

**Return value**

```text
4
```

Each pass yields one `char`. A letter and a combining accent can take two passes.

#### Diagnose a character literal

<!-- ava: reject id=text/boundary at=1:26 phase=lexer -->
```ava
fn main() { let letter = 'AB' }
```

**Diagnostic**

```text
a character must contain exactly one Unicode scalar
```

Put double quotes around `AB` to make it text.

#### Print braces and evaluate expressions in order

<!-- ava: run id=text/templates -->
```ava
import "std/io"

fn next(n: &mut i32) -> i32 { n += 1; n }

fn main() {
    var n = 0
    io.println("{{{next(n)}, {next(n)}}}")
}
```

**Output**

```text
{1, 2}
```

Double the braces that should appear literally.

#### Remove a common margin

<!-- ava: run id=text/multiline -->
```ava
import "std/io"

fn main() {
    let text = """
        one
          two
        """
    io.print(text.dedent())
}
```

**Output**

```text

one
  two
```

The opening newline remains. The line containing `two` keeps its two extra spaces. The text already ends with a newline.

#### Include Markdown in a comment

<!-- ava: check id=text/comments -->
`````ava
````
Example for readers
```ava
let answer = 42
```
````
fn main() { 42 }
`````

**Check**

```text
check ok
```

A shorter run of backticks inside the comment belongs to the example.

#### Find a substring

<!-- ava: eval id=text/search -->
```ava
fn main() {
    let s = "café"
    if s.contains("") and s.contains("fé") and not s.contains("x") {
        (s.find("é") ?? 0) as i32
    } else { -1 }
}
```

**Return value**

```text
3
```

An empty pattern matches at the start. The search returns a byte position.

#### Replace each separator

<!-- ava: run id=text/replace -->
```ava
import "std/strings" { replace }
import "std/io"
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    let out = replace("a,b,", ",", "|") catch _ { return 1 }
    io.println(out.as_str())
    0
}
```

**Output**

```text
a|b|
```

The trailing separator survives. The owned result uses the allocator requested by `main`.

#### String and str

Build a label from several pieces and reuse the same storage.

<!-- ava: run id=text/labels -->
```ava
import "std/io"
import "std/strings" { String }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var label = String.init()
    label.append("Room") catch _ { return 1 }
    label.push(' ') catch _ { return 1 }
    label.append("A") catch _ { return 1 }
    io.println(label.as_str())
    label.clear()
    label.append("café") catch _ { return 2 }
    io.println(label.as_str(), label.byte_len())
    0
}
```

**Output**

```text
Room A
café 5
```

`String` owns its UTF-8 storage. `as_str()` borrows it. Finish reading that view before changing the string. `push` takes one character and `append` takes text.

#### Split a configuration line

Read the first equals sign as the separator. Spaces around the name and value are optional.

<!-- ava: run id=text/fields -->
```ava
import "std/io"

fn main() -> i32 {
    let line = " channels = red,green,blue "
    let (key, value) = line.split_once('=') ?? { return 1 }
    io.println(key.trim())
    for field in value.trim().split(',') {
        io.println(field)
    }
    0
}
```

**Output**

```text
channels
red
green
blue
```

Without an equals sign the function returns status 1 before printing a key. The pieces borrow the original text.

#### Borrow text from a String

<!-- ava: eval id=text/owned -->
```ava
import "std/strings" { String }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    let title = String.from_str("Ava") catch _ { return -1 }
    let view = title.as_str()
    view.byte_len() as i32
}
```

**Return value**

```text
3
```

Use `str` while its owner is live. Keep the `String` when the text must survive.

#### Choose a normal form

<!-- ava: eval id=text/normalise -->
```ava
import "std/unicode"
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    let key = unicode.nfc("e\u{301}") catch _ { return -1 }
    if key.as_str() == "é" { 42 } else { 0 }
}
```

**Return value**

```text
42
```

Ordinary equality compares exact UTF-8. Normalise explicitly when canonical equivalence is part of the task.

### Structures

<!-- ava: eval id=types/point -->
```ava
struct Point { x: i32, y: i32 = 23 }

impl Point {
    fn sum(self: &Self) -> i32 { self.x + self.y }
}

fn main() -> i32 {
    let point = Point { x = 19 }
    point.sum()
}
```

**Return value**

```text
42
```

The default supplies 23 for `y`. The `impl` block supplies methods. The shared reference `&Self` lets `sum` read the point.

#### Update a receiver

<!-- ava: eval id=types/method -->
```ava
struct Counter { value: i32 = 0 }
impl Counter {
    fn add(self: &mut Self, n: i32) -> void { self.value += n }
}
fn main() {
    var counter = Counter {}
    counter.add(42)
    counter.value
}
```

**Return value**

```text
42
```

A mutable receiver requires a writable place. Replace `var` with `let` to see the diagnostic.

### Enums and pattern matching

<!-- ava: eval id=types/reading -->
```ava
enum Reading {
    Missing,
    Value(i32),
}

fn score(reading: Reading) -> i32 {
    match reading {
        Reading.Missing -> 0,
        Reading.Value(n) -> n * 2,
    }
}

fn main() -> i32 {
    score(Reading.Value(21))
}
```

**Return value**

```text
42
```

`Reading.Value` carries a number. The pattern binds it to `n`. Try `score(Reading.Missing)`, then remove the first arm to see how the checker reports an incomplete match.

#### Calculate an area

<!-- ava: eval id=types/area -->
```ava
enum Shape { Rectangle(i32, i32), Square(i32) }

fn area(shape: Shape) -> i32 {
    match shape {
        Shape.Rectangle(w, h) -> w * h,
        Shape.Square(s) -> s * s,
    }
}

fn main() { area(Shape.Rectangle(6, 7)) }
```

**Return value**

```text
42
```

Try `Shape.Square(8)` to get 64.

#### Declare metadata and numeric tags

<!-- ava: eval id=types/status -->
```ava
enum HttpStatus(@tag code: u16, retry: bool = false) {
    Ok = (200),
    Busy = (503, retry = true),
}

fn main() { HttpStatus.Busy.code as i32 }
```

**Return value**

```text
503
```

Every Busy value has the same code and retry flag. The tag supplies the numeric identity.

#### Pass unit as a payload

<!-- ava: eval id=types/payload -->
```ava
enum State { Empty, Finished(void) }

fn main() {
    let state = State.Finished(())
    match state {
        State.Empty -> 0,
        State.Finished(_) -> 1,
    }
}
```

**Return value**

```text
1
```

`Empty` takes no arguments. `Finished` takes one unit value.

#### Guard a range

<!-- ava: eval id=types/match -->
```ava
const BONUS = 42

fn classify(n: i32, enabled: bool) -> i32 {
    match n {
        BONUS -> 3,
        1..=9 if enabled -> 2,
        1..=9 -> 1,
        _ -> 0,
    }
}

fn main() { classify(7, true) }
```

**Return value**

```text
2
```

The first matching arm whose guard succeeds wins. Pass `false` to reach the next arm.

#### Spot a missing case

<!-- ava: reject id=types/uncovered at=2:5 -->
```ava
fn choose(ok: bool, flag: bool) -> i32 {
    match ok {
        true if flag -> 42,
        false -> 0,
    }
}

fn main() { choose(true, false) }
```

**Diagnostic**

```text
missing case 'true'
```

Add an unguarded `true` arm after the first arm.

### Option and a missing value

A missing reading and a measured zero have different meanings. Keep the distinction until the caller chooses a fallback.

<!-- ava: run id=outcomes/optional -->
```ava
import "std/io"

fn reading(index: i32) -> Option[i32] {
    let values = [0, 21]
    values.get(index)
}

fn main() {
    for i in [0, 1, 2] {
        let doubled = reading(i).map(fn(x) { x * 2 })
        io.println(doubled ?? -1)
    }
}
```

**Output**

```text
0
42
-1
```

`map` calls the function only for `Option.Some`. The fallback after `??` runs only for `Option.None`. Use `Result` when the caller also needs a reason.

### Return an error

<!-- ava: eval id=outcomes/digits -->
```ava
enum DigitError { OutOfRange }

fn digit(n: i32) -> Result[i32, DigitError] {
    if n < 0 or n > 9 { return Result.Err(DigitError.OutOfRange) }
    Result.Ok(n)
}

fn number(a: i32, b: i32) -> Result[i32, DigitError] {
    let tens = digit(a)?
    let ones = digit(b)?
    Result.Ok(10 * tens + ones)
}

fn main() -> i32 {
    number(4, 2) catch _ { -1 }
}
```

**Return value**

```text
42
```

`?` extracts a successful value or returns the error from `number`. The caller uses `catch` to choose a fallback. Try `number(4, 12)` to get −1.

#### Choose a fallback lazily

<!-- ava: eval id=errors/option -->
```ava
fn fallback(calls: &mut i32) -> i32 { calls += 1; 7 }

fn main() {
    var calls = 0
    let a: Option[i32] = Option.Some(34)
    let b: Option[i32] = Option.None
    let x = a ?? fallback(calls)
    let y = b ?? fallback(calls)
    x + y + calls
}
```

**Return value**

```text
42
```

Only the absent value needs the fallback, so the counter finishes at one.

#### Recover a particular error

<!-- ava: eval id=errors/result -->
```ava
enum Issue { Missing, Invalid }

fn main() {
    let value: Result[i32, Issue] = Result.Err(Issue.Missing)
    value catch e {
        match e { Issue.Missing -> 42, Issue.Invalid -> -1 }
    }
}
```

**Return value**

```text
42
```

Select the recovery policy in the caller.

#### Observe early propagation

<!-- ava: eval id=errors/propagate -->
```ava
fn work(calls: &mut i32) -> Result[i32, i32] {
    let first: Result[i32, i32] = Result.Err(7)
    let n = first?
    calls += 1
    Result.Ok(n)
}

fn main() {
    var calls = 0
    let answer = work(calls) catch e { e }
    answer + calls
}
```

**Return value**

```text
7
```

The counter stays at zero. Replace the failure with `Result.Ok(7)` to get 8.

#### Combine two sources of failure

<!-- ava: eval id=errors/convert -->
```ava
enum FileError { Missing }
enum MathError { Zero }
enum Issue { File(FileError), Math(MathError) }

fn divide(input: Result[i32, FileError]) -> Result[i32, Issue] {
    let divisor = input.map_err(Issue.File)?
    if divisor == 0 { return Result.Err(Issue.Math(MathError.Zero)) }
    Result.Ok(84 / divisor)
}

fn main() { divide(Result.Ok(2)) catch _ { -1 } }
```

**Return value**

```text
42
```

The constructor `Issue.File` adapts a file error. A zero divisor has its own variant.

#### Handle a result

<!-- ava: reject id=errors/unused at=3:5 -->
```ava
fn attempt() -> Result[i32, i32] { Result.Err(7) }
fn main() {
    attempt()
    42
}
```

**Diagnostic**

```text
expected 'void' as a standalone expression, found 'Result[i32, i32]'
```

Consume the result with `catch` or write `let _ = attempt()` to discard it intentionally.

#### Keep the tag when printing an outcome

<!-- ava: run id=errors/variant -->
```ava
import "std/io"

fn main() {
    let none: Option[i32] = Option.None
    let bad: Result[i32, u8] = Result.Err(7)
    io.println(Option.Some(0), none, bad)
}
```

**Output**

```text
Option.Some(0) Option.None Result.Err(7)
```

### Borrowing and allocation

#### Copy an array by value

<!-- ava: eval id=ownership/copy -->
```ava
fn main() -> i32 {
    var a = [42, 9]
    let b = a
    a[0] = 0
    b[0]
}
```

**Return value**

```text
42
```

#### Share one value and edit another

<!-- ava: eval id=ownership/borrow -->
```ava
fn add(n: &mut i32, delta: &i32) -> void { n += delta }

fn main() -> i32 {
    var n = 19
    let delta = 23
    add(n, delta)
    n
}
```

**Return value**

```text
42
```

The parameter types describe the permissions. An explicit `add(&mut n, &delta)` also works.

#### End the borrow after its last use

<!-- ava: eval id=ownership/last-use -->
```ava
fn main() -> i32 {
    var n = 19
    let r = &mut n
    r += 20
    n += 3
    n
}
```

**Return value**

```text
42
```

#### Reject overlapping arguments

<!-- ava: reject id=ownership/alias at=5:21 -->
```ava
fn move_one(a: &mut i32, b: &mut i32) -> void { a -= 1; b += 1 }

fn main() -> i32 {
    var a = [1, 41]
    move_one(a[0], a[0])
    a[1]
}
```

**Diagnostic**

```text
cannot take exclusive access while this binding is borrowed
```

#### Borrow two separate elements

<!-- ava: eval id=ownership/disjoint -->
```ava
fn move_one(a: &mut i32, b: &mut i32) -> void { a -= 1; b += 1 }

fn main() -> i32 {
    var a = [1, 41]
    move_one(a[0], a[1])
    a[1]
}
```

**Return value**

```text
42
```

#### Request storage once at entry

<!-- ava: run id=memory/application -->
```ava
import "std/memory" { Box }
import "std/io"
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    let x = Box[i32].new(42) catch _ { return 1 }
    io.println(x.value())
    0
}
```

**Output**

```text
42
```

`AppAllocator` lives until `main` has released its local owners. When a program asks for an application allocator the interpreter grows it in segments. The initial target is 8 MiB, obtained on demand. The default ceiling is 256 MiB of backing storage including headers. Fixed arrays, views and pointer records have a separate 64 MiB VM allowance.

For a shared allowance try `ava run train.ava --memory 512MiB` or set `AVA_MEMORY`. The interpreter protects one eighth of this allowance up to 16 MiB for VM storage. The VM may use more if space remains. A larger application request can still fail. Use `ava info` to see which mode is active.

For independent control, `--arena` requests a **fixed** arena and `--vm-memory` sets the VM limit. Using only the VM option leaves automatic growth enabled unless the environment also fixes the arena. Keep `--memory` separate from these two flags. A command-line mode overrides a conflicting environment mode. Without flags, choose either `AVA_MEMORY` or the independent variables.

For example, try `ava info --arena 16MiB --vm-memory 128MiB`. Both `run` and `eval` accept these options. A command-line size overrides `AVA_ARENA_SIZE` or `AVA_VM_MEMORY` respectively. Use positive byte counts up to 4294967295, or append KB, MB, GB, KiB, MiB or GiB. These limits cover accounted storage. The whole compiler process uses additional memory.

From the companion repository root, try `examples/host-files/batch.ava`. Twelve 512 × 512 grayscale images with one `f32` per pixel need 12 MiB. The program asks for that much storage without loading any images.

```sh
./ava run examples/host-files/batch.ava --arena 8MiB
```

With `--arena 8MiB` on macOS and Linux the interpreter prints `bytes 12582912` and then `full`. Rerun with `--arena 16MiB` or use the default growing allocator in a clean shell to see `reserved`. Alternatively, change `12usize` to `4usize` in a copy. The smaller request fits. For larger datasets, allocate a smaller buffer once and reuse it across batches.

On Linux x86-64, compare the original request with the native program.

```sh
./ava build examples/host-files/batch.ava -o batch && ./batch
```

The native allocator requests pages from Linux. It prints `reserved` on the second line if the request succeeds. Allocation can still fail, so handle the error in either mode.

#### Express a memory size

Use `KB`, `MB` and `GB` for powers of 1,000 and `KiB`, `MiB` and `GiB` for powers of 1,024. For input read at runtime use `memory.kb`, `mb`, `gb`, `kib`, `mib` or `gib`. They return `AllocError.Overflow` if the product cannot fit in a `usize`.

<!-- ava: run id=memory/units -->
```ava
import "std/io"
import "std/memory"
import "std/memory" { MiB }

fn main() {
    let bytes = memory.mib(96) catch _ { return }
    io.println(256 * MiB, bytes / MiB)
}
```

**Output**

```text
268435456 96
```

#### Compare three camera frames

Each grayscale frame has 32 × 32 pixels. Keep the last frame and borrow the unused space for the next frame and its change mask. The child ends on return, so a third frame needs no additional storage.

<!-- ava: run id=memory/camera -->
```ava
import "std/array"
import "std/io"
import "std/memory" { Arena, AllocError, KiB }

const pixels: usize = 32usize * 32usize

fn changes(work: &mut Arena, previous: &mut [?]u8, first: usize)
    -> Result[usize, AllocError]
{
    var temp = work.scratch()
    var frame = array.filled([pixels], 0u8) with (allocator = temp)?
    var mask = array.filled([pixels], 0u8) with (allocator = temp)?

    var count = 0usize
    for i in 0..pixels {
        if i >= first { frame[i] = 255u8 }
        if frame[i] != previous[i] { mask[i] = 1u8 }
        previous[i] = frame[i]
    }
    for i in 0..pixels { count += mask[i] as usize }
    Result.Ok(count)
}

fn demo() -> Result[void, AllocError] {
    var bytes: [3 * KiB]u8 = 0
    var work = Arena.new(bytes)
    var previous = array.filled([pixels], 0u8) with (allocator = work)?
    for first in [768usize, 256usize, 256usize] {
        let n = changes(work, previous, first)?
        io.println("changed", n, "parent bytes", work.used())
    }
    Result.Ok(())
}

fn main() -> i32 {
    demo() catch _ { io.println("allocation failed"); return 1 }
    0
}
```

**Output**

```text
changed 256 parent bytes 1024
changed 512 parent bytes 1024
changed 0 parent bytes 1024
```

Remove `temp` and allocate both buffers from `work`. The first frame then uses all 3 KiB and the next allocation fails. A scratch scope recovers storage. Changes to `previous` survive.

#### Grow, reuse and release segments

Choose the backing provider once. A segment holds its own header plus aligned allocations. The initial target is a payload size. The limit counts the entire backing grant.

<!-- ava: run id=memory/segments -->
```ava
import "std/memory" { Allocator, Arena, AllocError, Resettable, Layout, SegmentedArena }
import "std/io"

fn main() -> i32 {
    var bytes: [4096]u8 = 0
    var parent = Arena.new(bytes)
    var work = SegmentedArena.new(initial = 8, limit = 1024) with (allocator = parent)
    let eight = Layout.new(8, 1) catch _ { return 1 }
    let a = work.reserve(eight) catch _ { return 2 }
    let b = work.reserve(eight) catch _ { return 3 }
    io.println(work.capacity(), work.used(), work.segments())
    drop(a)
    drop(b)
    work.reset()
    work.trim() catch _ { return 4 }
    0
}
```

**Output**

```text
24 16 2
```

The first segment holds 8 payload bytes and the second holds 16. The two grants occupy 16 in total. After dependent owners have ended, `reset()` rewinds the cursors for reuse. `trim()` attempts to return the segments to the backing provider. A retaining provider may keep those bytes. Use `work.scratch()` for temporary space above an existing prefix. Ending that scope recovers space, but changes to earlier values remain.

Use `work.segment(0)` for the first segment, `work.backing()` for the whole chain and `work.largest_fit()` for the largest payload that fits a remaining contiguous tail. Aggregate free space may exceed that amount.

#### Observe the first grant

<!-- ava: eval id=memory/arena -->
```ava
import "std/memory" { Arena, Inspect }
import "std/collections" { List }

fn main() -> i32 {
    var storage: [64]u8 = 0
    var a = Arena.new(storage)
    var list = List[i32].init() with (allocator = a)
    list.append(42) catch _ { return -1 }
    a.stats().live as i32
}
```

**Return value**

```text
16
```

The list asks for four 4-byte slots on its first append.

#### Handle a small arena

<!-- ava: eval id=memory/limit -->
```ava
import "std/memory" { Arena, Inspect }
import "std/collections" { List }

fn main() -> i32 {
    var storage: [8]u8 = 0
    var a = Arena.new(storage)
    var list = List[i32].init() with (allocator = a)
    list.append(42) catch _ { return -1 }
    a.stats().live as i32
}
```

**Return value**

```text
-1
```

The list asks for four 4-byte slots on its first append.

#### Return storage to the parent

<!-- ava: eval id=memory/return -->
```ava
import "std/memory" { Box, AllocError }
import "std/memory" { AppAllocator }

fn make() -> Result[Box[i32], AllocError] with (allocator: &mut AppAllocator) {
    Box[i32].new(42)
}

fn main() -> i32 with (allocator: &mut AppAllocator) {
    let x = make() catch _ { return -1 }
    x.value()
}
```

**Return value**

```text
42
```

#### Reject an escaping allocator handle

<!-- ava: reject id=memory/escape at=2:4 -->
```ava
import "std/memory" { ReservationSource, Arena }
fn invalid() -> ReservationSource {
    var bytes: [64]u8 = 0
    var arena = Arena.new(bytes)
    ReservationSource.capture(arena)
}
fn main() -> i32 { drop(invalid()); 0 }
```

**Diagnostic**

```text
returned value depends on a local allocator or local backing storage
```

The local backing array would disappear on return.

#### Use an owner only once

<!-- ava: reject id=memory/move at=7:5 -->
```ava
import "std/memory" { Box }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    let x = Box[i32].new(42) catch _ { return -1 }
    drop(x)
    x.value()
}
```

**Diagnostic**

```text
value 'x' is used after being moved
```

#### Give a helper a smaller budget

<!-- ava: eval id=memory/override -->
```ava
import "std/memory" { Box, Arena }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var bytes: [1]u8 = 0
    var small = Arena.new(bytes)
    let x = Box[i32].new(42) with (allocator = small)
    if x.is_err() { 42 } else { 0 }
}
```

**Return value**

```text
42
```

A failed explicit allocation never falls back to the application allocator.

#### Clean up on propagation

<!-- ava: eval id=memory/defer -->
```ava
fn work(n: &mut i32) -> Option[i32] {
    defer { n += 1 }
    let missing: Option[i32] = Option.None
    let x = missing?
    Option.Some(x)
}

fn main() -> i32 {
    var n = 41
    let _ = work(n)
    n
}
```

**Return value**

```text
42
```

#### Separate retired bytes from reusable bytes

<!-- ava: eval id=memory/release -->
```ava
import "std/memory" { Box, Arena, Inspect }

fn main() -> i32 {
    var bytes: [64]u8 = 0
    var arena = Arena.new(bytes)
    let x = Box[i32].new(42) with (allocator = arena) catch _ { return -1 }
    drop(x)
    (arena.stats().retained ?? 0) as i32
}
```

**Return value**

```text
4
```

The arena keeps the four bytes until reset.

### Collections

Choose a type by the operation you need. Import the names in the middle column from `std/collections`. For example, `List[T]` is the short name for `ArrayList[T]`. Import either name. The fixed-capacity examples use the separate `std/collections/fixed` import.

| I need to | Start with | Other choices |
|---|---|---|
| Edit a sequence by position | [List](#list-and-arraylist) | [LinkedList](#linkedlist), [fixed.List](#fixed-capacity-collections) |
| Look up a value by key | [Map](#map-and-hashmap) | [TreeMap](#treemap-and-treeset) for ordered queries |
| Keep each value once | [Set](#set-and-hashset) | [TreeSet](#treemap-and-treeset) for sorted values |
| Undo the last change | [Stack](#stack-and-arraystack) | [LinkedStack](#linkedstack-and-linkedqueue) |
| Process arrivals in order | [Queue](#queue-and-arrayqueue) | [LinkedQueue](#linkedstack-and-linkedqueue) |
| Add or remove at either end | [Deque](#deque-and-arraydeque) | [fixed.Deque](#fixed-capacity-collections) |
| Take the next job by priority | [PriorityQueue](#priorityqueue-and-heappriorityqueue) | [BinaryHeap and StableHeap](#binaryheap-and-stableheap) |
| Transform a sequence | [Filter, map and fold](#filter-map-take-and-fold) | [Collect into a set](#collect-a-list-into-a-set) |

#### List and ArrayList

A sensor sent its middle reading late. Start with an empty `List[i32]`, append two values, insert the missing reading and correct it in place.

<!-- ava: run id=collections/readings -->
```ava
import "std/io"
import "std/collections" { List }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var readings = List[i32].init()
    readings.append(12) catch _ { return 1 }
    readings.append(18) catch _ { return 1 }
    readings.insert(1, 14) catch _ { return 1 }
    readings[1] += 1

    io.println(readings.len(), readings[1])
    io.println(readings.get(3) ?? -1)
    for value in readings { io.println(value) }
    0
}
```

**Output**

```text
3 15
-1
12
15
18
```

Positions start at zero. `readings[1]` requires an existing element. For a copyable value, `get(3)` returns `Option.None` here. The application supplies storage once at construction. If a growth request fails the example exits with status 1.


| With a mutable `List[T]` named `xs` | What happens |
|---|---|
| `List[i32].from_array([4, 9])` or `List[i32].from_slice(row)` | Copy initial elements into owned storage. Handle the allocation result. |
| `xs.len()`, `xs.is_empty()`, `xs.capacity()` | Read the number of live items, whether it is zero and the available slots including live ones. |
| `xs.reserve(n)`, `xs.reserve_additional(n)` | Request room for at least `n` items in total or `n` more. A reservation does not append any items. |
| `xs.append(x)`, `xs.insert(i, x)` | Add at the end or before position `i`. An insertion position may equal the length. |
| `xs.get_ref(i)`, `xs.get_mut(i)` | Borrow an existing item if present. Finish using the borrow before growing the list. |
| `xs.replace(i, x)` | Replace a valid item and return the previous one. |
| `xs.remove(i)`, `xs.swap_remove(i)` | Return the item if present. The first shifts the tail. The second fills the gap with the last item. |
| `xs.pop()`, `xs.clear()` | Take the last item if present, or discard all items and retain capacity. |
| `xs.as_slice()`, `xs.copy_into(dst)` | Borrow the live prefix, or copy the items into a sufficiently large destination. |
| `xs.iter()`, `xs.iter_mut()`, `xs.into_iter()` | Read, edit through a borrow, or consume the list. |

#### Keep names in a List

For literal labels you can store `StaticStr`. For names built from input use an owned `String`.

<!-- ava: run id=collections/names -->
```ava
import "std/collections" { List }
import "std/io"
import "std/memory" { AppAllocator }
import "std/strings" { String }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var labels = List[StaticStr].init()
    labels.append("owner") catch _ { return 1 }
    var names = List[String].init()
    for name in "Ada,Grace".split(',') {
        let owned = String.from_str(name) catch _ { return 2 }
        names.append(owned) catch _ { return 3 }
    }
    for person in names.iter() {
        io.println(labels[0].as_str(), person.as_str())
    }
    0
}
```

**Output**

```text
owner Ada
owner Grace
```

The list takes ownership of the string at `append`. Iterating borrows each name so the list remains usable.

#### Remove a cancelled stop

A trip visits stops 10, 20, 30 and 40 in that order. Remove the cancelled second stop, then change the final stop.

<!-- ava: run id=collections/edits -->
```ava
import "std/io"
import "std/collections" { List }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var route = List[i32].from_array([10, 20, 30, 40]) catch _ { return 1 }
    let cancelled = route.remove(1) ?? { return 2 }
    let previous = route.replace(2, 45)
    io.println(cancelled, previous)
    io.println(route.pop() ?? -1, route.len())
    io.println(route[0], route[1])
    route.clear()
    io.println(route.is_empty())
    0
}
```

**Output**

```text
20 40
45 2
10 30
true
```

Try `swap_remove(1)`. The last stop moves to position 1. Now `replace` returns 30 and the two stops left after `pop` are 10 and 40.

#### Copy a slice and keep a snapshot

Copy only the middle two readings. Reserve space for one more and copy the result back to a fixed array.

<!-- ava: run id=collections/snapshot -->
```ava
import "std/io"
import "std/collections" { List }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    let all = [3, 8, 5, 9]
    var xs = List[i32].from_slice(all[1..3]) catch _ { return 1 }
    xs.reserve_additional(1) catch _ { return 2 }
    xs.append(7) catch _ { return 3 }
    var saved: [3]i32 = 0
    let copied = xs.copy_into(saved) ?? { return 4 }
    xs[0] = 0
    io.println(copied, saved, xs[0])
    0
}
```

**Output**

```text
3 [8, 5, 7] 0
```

A snapshot survives the edit. For a temporary read without copying, [borrow the live prefix](#borrow-the-live-prefix-and-save-a-copy).

#### Find a median and count ties

Sort five response times. Subtract the first index of the median from the first position past it.

<!-- ava: run id=collections/median -->
```ava
import "std/io"
import "std/collections" { List }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var ms = List[i32].from_array([12, 7, 9, 18, 9]) catch _ { return 1 }
    ms.sort()
    let middle = ms[ms.len() / 2]
    io.println(middle, ms.upper_bound(middle) - ms.lower_bound(middle))
    0
}
```

**Output**

```text
9 2
```

The input has an odd, positive length. Before using this on arbitrary data, decide what an empty input or an even number of samples should mean.

#### Supply a small arena explicitly

<!-- ava: eval id=collections/list -->
```ava
import "std/collections" { ArrayList }
import "std/memory" { Arena }

fn main() -> i32 {
    var bytes: [64]u8 = 0
    var arena = Arena.new(bytes)
    var scores = ArrayList[i32].init() with (allocator = arena)
    scores.append(19) catch _ { return -1 }
    scores.append(23) catch _ { return -1 }
    scores[0] + scores[1]
}
```

**Return value**

```text
42
```

The arena uses the storage in `bytes`. Supply the allocator once when creating the list. Each append can fail if the arena runs out of space. Try reducing the buffer to one byte.

#### Start from a fixed array

<!-- ava: eval id=collections/initialise -->
```ava
import "std/collections" { List }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    let a = List[i32].from_array([19, 23]) catch _ { return -1 }
    a[0] + a[1]
}
```

**Return value**

```text
42
```

#### LinkedList

Restore a missing first page and add the last page. Remove pages from either end until the middle one remains.

<!-- ava: run id=collections/linked-ends -->
```ava
import "std/io"
import "std/collections" { LinkedList }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var pages = LinkedList[i32].init()
    pages.push_back(2) catch _ { return 1 }
    pages.push_front(1) catch _ { return 1 }
    pages.push_back(3) catch _ { return 1 }
    io.println(pages.pop_front() ?? 0, pages.pop_back() ?? 0)
    io.println(pages.len(), pages.pop_front() ?? 0)
    0
}
```

**Output**

```text
1 3
1 2
```

Choose a contiguous `List` when indexing and borrowing slices are the main operations.

#### Remove from opposite ends

<!-- ava: eval id=collections/linked -->
```ava
import "std/collections" { LinkedList }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var a = LinkedList[i32].from_array([19, 0, 23]) catch _ { return -1 }
    let first = a.pop_front() ?? 0
    first + (a.pop_back() ?? 0)
}
```

**Return value**

```text
42
```

#### Map and HashMap

A shop needs to distinguish an empty shelf from an unknown product. The product number is the key.

<!-- ava: run id=collections/inventory -->
```ava
import "std/io"
import "std/collections" { Map }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var stock = Map[i32, i32].init()
    let _ = stock.put(101, 5) catch _ { return 1 }
    stock[101] -= 2
    let previous = stock.put(101, 0) catch _ { return 2 }
    io.println(previous ?? -1, stock.len())
    io.println(stock.get(101) ?? -1, stock.get(202) ?? -1)
    io.println(stock.remove(101) ?? -1, stock.contains_key(101))
    0
}
```

**Output**

```text
3 1
0 -1
0 false
```

`put` returns the previous value if there was one. `get` and `remove` return an option. We chose −1 to show a missing key because stock cannot be negative. Only use `stock[key]` when the key exists.

#### Look up a String key with borrowed text

Keep the service table alive and look up more than one label without allocating a fresh key for each query.

<!-- ava: run id=collections/lookup -->
```ava
import "std/collections" { Map }
import "std/io"
import "std/memory" { AppAllocator }
import "std/strings" { String }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var ports = Map[String, i32].init()
    let key = String.from_str("web") catch _ { return 1 }
    let _ = ports.put(key, 8080) catch _ { return 2 }
    for name in "web,mail".split(',') {
        io.println(name, ports.get_by(name) ?? -1)
    }
    0
}
```

**Output**

```text
web 8080
mail -1
```

Use `get_by` with a compatible borrowed key. The table owns the inserted `String`.

#### Replace a value for the same key

<!-- ava: eval id=collections/map -->
```ava
import "std/collections" { HashMap }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var m = HashMap[i32, i32].init()
    let _ = m.put(7, 0) catch _ { return 1 }
    let _ = m.put(7, 41) catch _ { return 2 }
    m[7] + m.len() as i32
}
```

**Return value**

```text
42
```

#### Set and HashSet

A scanner can report a ticket more than once. Print each ticket on its first arrival and then cancel ticket 18.

<!-- ava: run id=collections/arrivals -->
```ava
import "std/io"
import "std/collections" { Set }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var seen = Set[i32].init()
    for ticket in [18, 12, 18, 31, 12] {
        let fresh = seen.insert(ticket) catch _ { return 1 }
        if fresh { io.println(ticket) }
    }
    let removed = seen.remove(18)
    io.println(removed, seen.contains(18), seen.len())
    0
}
```

**Output**

```text
18
12
31
true false 2
```

The order comes from the input. Traversing a hash set afterwards need not reproduce it.

#### Count distinct items

<!-- ava: eval id=collections/set -->
```ava
import "std/collections" { HashSet }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var seen = HashSet[i32].init()
    for x in [1, 2, 1] { let _ = seen.insert(x) catch _ { return -1 } }
    seen.len() as i32
}
```

**Return value**

```text
2
```

#### Stack and ArrayStack

##### Undo and redo a change

Undo and redo use two stacks. `push` adds to the top. `pop` removes the most recent item and returns `Option.None` on an empty stack.

<!-- ava: eval id=collections/stack -->
```ava
import "std/collections" { Stack }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var undo = Stack[i32].init()
    var redo = Stack[i32].init()
    undo.push(42) catch _ { return -1 }
    redo.push(undo.pop() ?? 0) catch _ { return -2 }
    redo.pop() ?? 0
}
```

**Return value**

```text
42
```

#### Check balanced brackets with a Stack

A stack remembers which closing bracket is due next. Ignore all other characters.

<!-- ava: run id=apps/groups -->
```ava
import "std/collections/fixed" as fixed
import "std/io"

fn balanced(text: str) -> Option[bool] {
    var expected = fixed.Stack[char, 16].init()
    for c in text.chars() {
        if c == '(' {
            expected.push(')') catch _ { return Option.None }
        } else if c == '[' {
            expected.push(']') catch _ { return Option.None }
        } else if c == ')' or c == ']' {
            if expected.pop() != Option.Some(c) { return Option.Some(false) }
        }
    }
    Option.Some(expected.is_empty())
}

fn main() {
    for text in ["a[(b)]", "([)]", "x("] {
        io.println(balanced(text) ?? false)
    }
}
```

**Output**

```text
true
false
false
```

`Option.None` means the nesting exceeded 16 levels. This caller treats that as a failed check. The function distinguishes exhaustion from mismatched brackets.

#### Queue and ArrayQueue

##### Reuse the front of a queue

Serve the first arrival with `dequeue`, then put a new job at the back with `enqueue`. The two jobs still waiting are 19 and 23.

<!-- ava: eval id=collections/queue -->
```ava
import "std/collections" { Queue }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var jobs = Queue[i32].from_array([7, 19]) catch _ { return -1 }
    let _ = jobs.dequeue()
    jobs.enqueue(23) catch _ { return -2 }
    (jobs.dequeue() ?? 0) + (jobs.dequeue() ?? 0)
}
```

**Return value**

```text
42
```

#### LinkedStack and LinkedQueue

Keep incoming jobs in arrival order. Undo finished jobs in reverse order.

<!-- ava: run id=collections/linked-work -->
```ava
import "std/io"
import "std/collections" { LinkedStack, LinkedQueue }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var waiting = LinkedQueue[i32].init()
    var done = LinkedStack[i32].init()
    for id in [17, 24] { waiting.enqueue(id) catch _ { return 1 } }
    while not waiting.is_empty() {
        let job = waiting.dequeue() ?? { return 2 }
        done.push(job) catch _ { return 3 }
    }
    io.println(done.pop() ?? -1, done.pop() ?? -1)
    0
}
```

**Output**

```text
24 17
```

Switch both types to the short names `Stack` and `Queue` and update the import. The same operations work with the array implementations.

#### Deque and ArrayDeque

Report a rolling three-day average. Keep a running sum and subtract the oldest reading when it leaves the window.

<!-- ava: run id=collections/moving-average -->
```ava
import "std/io"
import "std/collections" { Deque }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var days = Deque[i32].init()
    var sum = 0
    for value in [6, 9, 12, 18, 15] {
        if days.len() == 3 { sum -= days.pop_front() ?? 0 }
        days.push_back(value) catch _ { return 1 }
        sum += value
        if days.len() == 3 { io.println(sum / 3) }
    }
    0
}
```

**Output**

```text
9
13
15
```

Only three readings are live. We use integer division and small positive inputs. Change the last value and only the last line changes.

#### Push at either end

<!-- ava: eval id=collections/deque -->
```ava
import "std/collections" { Deque }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var line = Deque[i32].init()
    line.push_back(23) catch _ { return -1 }
    line.push_front(19) catch _ { return -2 }
    (line.pop_front() ?? 0) + (line.pop_back() ?? 0)
}
```

**Return value**

```text
42
```

#### PriorityQueue and HeapPriorityQueue

##### Break priority ties in insertion order

Pass the priority first and the job second to `push`. `pop` returns the pair. Here both jobs have priority 5. The first arrival wins the tie.

<!-- ava: eval id=collections/heap -->
```ava
import "std/collections" { PriorityQueue }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var q = PriorityQueue[i32, i32].init()
    q.push(5, 42) catch _ { return -1 }
    q.push(5, 7) catch _ { return -2 }
    let (_, first) = q.pop() ?? (0, 0)
    first
}
```

**Return value**

```text
42
```

#### BinaryHeap and StableHeap

Use `BinaryHeap` when the item is its own priority. These are the next three deadlines in minutes.

<!-- ava: run id=collections/binary -->
```ava
import "std/io"
import "std/collections" { BinaryHeap }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var times = BinaryHeap[i32].init()
    for time in [30, 10, 20] { times.push(time) catch _ { return 1 } }
    while not times.is_empty() { io.println(times.pop() ?? -1) }
    0
}
```

**Output**

```text
10
20
30
```

Use `.max()` to take the greatest value first. Use `StableHeap` when two records can compare equal and arrival order matters.

#### Dispatch jobs with equal deadlines

Compare only the due time. Look at the order of the two jobs due at minute 10.

<!-- ava: run id=collections/stable -->
```ava
import "std/io"
import "std/collections" { StableHeap }
import "std/memory" { AppAllocator }
import "std/order" { Order, Ordering }

struct Job { due: i32, id: i32 }

fn earlier(a: &Job, b: &Job) -> Ordering { a.due.compare(b.due) }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var jobs = StableHeap[Job].by(earlier)
    jobs.push(Job { due = 10, id = 8 }) catch _ { return 1 }
    jobs.push(Job { due = 5, id = 9 }) catch _ { return 1 }
    jobs.push(Job { due = 10, id = 2 }) catch _ { return 1 }
    for job in jobs.into_iter() { io.println(job.id) }
    0
}
```

**Output**

```text
9
8
2
```

Changing the last deadline to 4 puts job 2 first. `into_iter()` takes ownership of the heap.

#### Fixed capacity collections

A device can hold two pending samples. Record a failed third enqueue, take one sample and retry.

<!-- ava: run id=collections/fixed-window -->
```ava
import "std/io"
import "std/collections/fixed" as fixed

fn main() -> i32 {
    var pending = fixed.Queue[i32, 2].init()
    pending.enqueue(11) catch _ { return 1 }
    pending.enqueue(12) catch _ { return 1 }
    io.println(pending.enqueue(13).is_err())
    io.println(pending.dequeue() ?? -1)
    pending.enqueue(13) catch _ { return 2 }
    io.println(pending.dequeue() ?? -1, pending.dequeue() ?? -1)
    0
}
```

**Output**

```text
true
11
12 13
```

These slots live inside the collection. The final argument is the capacity. The same import provides `fixed.Stack[T, N]`, `fixed.Deque[T, N]`, `fixed.List[T, N]`, `fixed.BinaryHeap[T, N]`, `fixed.StableHeap[T, N]` and `fixed.PriorityQueue[P, T, N]`.

#### Count events with a fixed Map and Set

There are only two possible sensor IDs. Store their counts without requesting an application allocator.

<!-- ava: run id=collections/fixed-map -->
```ava
import "std/io"
import "std/collections/fixed" as fixed

fn main() -> i32 {
    var counts = fixed.Map[i32, i32, 2].init()
    var active = fixed.Set[i32, 2].init()
    for id in [11, 11, 24, 11] {
        let n = counts.get(id) ?? 0
        let _ = counts.put(id, n + 1) catch _ { return 1 }
        let _ = active.insert(id) catch _ { return 2 }
    }
    io.println(active.len(), counts[11], counts[24])
    0
}
```

**Output**

```text
2 3 1
```

Replace the last 11 with a third distinct key. The map refuses the new entry. Updating an existing key still works at capacity.

#### Keep a bounded work list

Move a job from a fixed deque to a stack of completed jobs. Then choose the earliest queued priority.

<!-- ava: run id=collections/fixed-work -->
```ava
import "std/io"
import "std/collections/fixed" as fixed

fn main() -> i32 {
    var todo = fixed.Deque[i32, 2].init()
    var done = fixed.Stack[i32, 2].init()
    todo.push_back(10) catch _ { return 1 }
    todo.push_front(20) catch _ { return 1 }
    done.push(todo.pop_front() ?? -1) catch _ { return 1 }
    io.println(done.pop() ?? -1, todo.pop_back() ?? -1)

    var queue = fixed.PriorityQueue[i32, i32, 2].init()
    queue.push(3, 10) catch _ { return 2 }
    queue.push(1, 20) catch _ { return 2 }
    let (priority, id) = queue.pop() ?? { return 3 }
    io.println(priority, id)
    0
}
```

**Output**

```text
20 10
1 20
```

In this queue a smaller number wins. Both jobs fit. Reducing the queue capacity to one makes the second push fail.

#### Recover a refused item

<!-- ava: eval id=collections/fixed -->
```ava
import "std/collections/fixed" as fixed

fn main() -> i32 {
    var a = fixed.List[i32, 1].from_array([1]) catch _ { return -1 }
    a.append_or_return(42) catch refused { return refused.1 }
    0
}
```

**Return value**

```text
42
```

#### Clear and refill a list

<!-- ava: eval id=collections/clear -->
```ava
import "std/collections" { List }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var a = List[i32].from_array([1]) catch _ { return -1 }
    a.clear()
    a.append(42) catch _ { return -2 }
    a[0]
}
```

**Return value**

```text
42
```

#### TreeMap and TreeSet

Choose the first appointment at or after 10. Then take each distinct hour in ascending order.

<!-- ava: run id=collections/appointments -->
```ava
import "std/io"
import "std/collections" { TreeMap, TreeSet }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var bookings = TreeMap[i32, i32].init()
    var hours = TreeSet[i32].init()
    for hour in [14, 9, 11, 9] {
        let _ = bookings.put(hour, hour + 100) catch _ { return 1 }
        let _ = hours.insert(hour) catch _ { return 2 }
    }
    let (hour, room) = bookings.lower_bound(10) ?? { return 3 }
    io.println(hour, room)
    while not hours.is_empty() { io.println(hours.pop_first() ?? -1) }
    0
}
```

**Output**

```text
11 111
9
11
14
```

`lower_bound` includes an exact match. Try 11 with `upper_bound` to find the first strictly later booking. Both lookups can miss.

#### Find the first key at or above a limit

<!-- ava: eval id=collections/tree -->
```ava
import "std/collections" { TreeMap }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var m = TreeMap[i32, i32].init()
    let _ = m.put(9, 42) catch _ { return 1 }
    let _ = m.put(3, 7) catch _ { return 2 }
    let (_, value) = m.lower_bound(4) ?? { return 3 }
    value
}
```

**Return value**

```text
42
```

#### Edit a list and find the first alert

A thermometer reads two degrees too low. Correct the readings in place and find the first corrected temperature above 30.

<!-- ava: run id=collections/calibration -->
```ava
import "std/io"
import "std/collections" { List }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var values = List[i32].from_array([22, 29, 30]) catch _ { return 1 }
    for value in values.iter_mut() { value += 2 }
    var cursor = values.iter()
    let alert = cursor.find(fn(v) { v > 30 }) ?? { return 2 }
    io.println(alert)
    io.println(values[0], values[2])
    0
}
```

**Output**

```text
31
24 32
```

The cursor stops at the first match. A fresh `values.iter()` starts at the first reading.

#### Resume a cursor

<!-- ava: eval id=collections/iterator -->
```ava
import "std/collections" { List }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    let a = List[i32].from_array([0, 42]) catch _ { return -1 }
    var it = a.into_iter()
    let _ = it.next()
    it.next() ?? 0
}
```

**Return value**

```text
42
```

#### Filter, map, take and fold

<!-- ava: eval id=collections/transform -->
```ava
import "std/collections" { List }
import "std/memory" { AppAllocator }

fn positive(x: &i32) -> bool { x > 0 }
fn double(x: i32) -> i32 { x * 2 }
fn sum(a: i32, b: i32) -> i32 { a + b }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    let a = List[i32].from_array([-1, 9, 12, 30]) catch _ { return -1 }
    let kept = a.iter().filter(positive).copied()
    kept.map(double).take(2).fold(0, sum)
}
```

**Return value**

```text
42
```

The first two positive numbers are 9 and 12. Doubling happens as the fold requests each value.

#### Reduce an empty list

<!-- ava: eval id=collections/reduce -->
```ava
import "std/collections" { List }
import "std/memory" { AppAllocator }

fn sum(a: i32, b: i32) -> i32 { a + b }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    let a = List[i32].init()
    a.into_iter().reduce(sum) ?? 42
}
```

**Return value**

```text
42
```

#### Transfer an owner into the cursor

<!-- ava: eval id=collections/drain -->
```ava
import "std/collections" { List }
import "std/memory" { Box }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var items = List[Box[i32]].init()
    let x = Box[i32].new(42) catch _ { return -1 }
    items.append(x) catch _ { return -2 }
    var it = items.into_iter()
    let y = it.next() ?? { return -3 }
    y.value()
}
```

**Return value**

```text
42
```

#### Collect a list into a set

<!-- ava: eval id=collections/convert -->
```ava
import "std/collections" { List, HashSet }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    let a = List[i32].from_array([7, 7, 8]) catch _ { return -1 }
    let seen: HashSet[i32] = a.into_iter().collect[HashSet[i32], AppAllocator]() catch _ { return -2 }
    seen.len() as i32
}
```

**Return value**

```text
2
```

#### Borrow the live prefix and save a copy

<!-- ava: eval id=collections/view -->
```ava
import "std/collections" { List }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var a = List[i32].from_array([42]) catch _ { return -1 }
    let view = a.as_slice()
    let x: i32 = view[0]
    a.clear()
    x
}
```

**Return value**

```text
42
```

#### Read a deque in logical order

<!-- ava: run id=collections/inspect -->
```ava
import "std/io"
import "std/collections" { Deque }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var q = Deque[i32].with_capacity(4) catch _ { return 1 }
    for i in [1, 2, 3, 4] { q.push_back(i) catch _ { return 2 } }
    let _ = q.pop_front()
    q.push_back(5) catch _ { return 3 }
    io.println(q)
    0
}
```

**Output**

```text
ArrayDeque[2, 3, 4, 5]
```

Printing leaves the front item available for `pop_front`.

#### Find a route through a building

Rooms are numbered from 0 to 4. From room 0 we can reach rooms 1 and 2. A corridor in the reverse direction is a separate entry. Find the fewest doors to room 4.

<!-- ava: run id=apps/route -->
```ava
import "std/io"
import "std/collections" { Queue }
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    let doors: [5, 5]bool = [
        [false, true,  true,  false, false],
        [true,  false, false, true,  false],
        [true,  false, false, true,  true ],
        [false, true,  true,  false, true ],
        [false, false, true,  true,  false],
    ]
    var distance: [5]i32 = -1
    var pending = Queue[usize].init()
    distance[0] = 0
    pending.enqueue(0) catch _ { return 1 }

    while not pending.is_empty() {
        let room = pending.dequeue() ?? { return 2 }
        for next in 0..doors.len() {
            if not doors[room, next] or distance[next] >= 0 { continue }
            distance[next] = distance[room] + 1
            pending.enqueue(next) catch _ { return 1 }
        }
    }
    io.println(distance)
    0
}
```

**Output**

```text
[0, 1, 1, 2, 2]
```

The queue visits rooms in increasing distance. Marking a room when we enqueue it avoids duplicate visits. Close the door from 2 to 4. The last distance becomes 3. Close the door from 3 to 4 as well and it stays −1. Scanning one full row per visited room takes at most `n²` checks for `n` rooms.

### Sort and search

<!-- ava: eval id=ordering/search -->
```ava
import "std/sort" { sort, binary_search }

fn main() -> i32 {
    var scores = [42, 7, 19]
    scores.sort()
    let index = binary_search(scores, 42) ?? scores.len()
    index as i32
}
```

**Return value**

```text
2
```

Sorting puts 42 at the last index. Search for 43 instead and `??` supplies the length, 3.

#### Keep the order of ties

<!-- ava: eval id=sort/stable -->
```ava
import "std/sort" { sort_by }

fn group(x: &i32) -> i32 { x / 100 }

fn main() -> i32 {
    var a = [204, 142, 111]
    sort_by(a, group)
    a[0] % 100
}
```

**Return value**

```text
42
```

Both 142 and 111 belong to group one. The earlier value stays first.

#### Find an insertion position

<!-- ava: eval id=sort/search -->
```ava
import "std/sort" { lower_bound, binary_search }

fn main() -> i32 {
    let a = [10, 20, 40]
    if binary_search(a, 30).is_some() { return -1 }
    lower_bound(a, 30) as i32
}
```

**Return value**

```text
2
```

#### Reuse storage across two sorts

<!-- ava: eval id=sort/scratch -->
```ava
import "std/sort" { sort, FixedScratch }

fn main() -> i32 {
    var work = FixedScratch[i32, 8].init()
    var a = [19, 21, 23, 25, 27, 29, 31, 33, 20, 22, 24, 26, 28, 30, 32, 34, 36]
    var b = [23, 25, 27, 29, 31, 33, 35, 37, 24, 26, 28, 30, 32, 34, 36, 38, 40]
    sort(a, scratch = work)
    sort(b, scratch = work)
    a[0] + b[0]
}
```

**Return value**

```text
42
```

#### Gather and scatter by position

<!-- ava: eval id=sort/indices -->
```ava
import "std/sort" { IndexError, gather_into, scatter_into }

fn main() -> i32 {
    let a = [10, 20, 30, 40]
    let ids: [3]usize = [2, 0, 2]
    var out: [3]i32 = 0
    if gather_into(a, ids, out).is_err() { return -1 }
    if out != [30, 10, 30] { return -2 }
    let updates = [5, 7, 9]
    var dst = a
    if scatter_into(updates, ids, dst).is_err() { return -3 }
    if dst != [7, 20, 9, 40] { return -4 }
    42
}
```

**Return value**

```text
42
```

The last update wins when two destinations are equal. Both operations check the entire index vector before the first write.

### Console input

The commands below expect a source file called `answer.ava`. The displayed output includes the final newline.

#### Double a number

<!-- ava: run id=io/input stdin=21 -->
```ava
import "std/io"

fn main() -> i32 {
    var input = io.stdin()
    let n = input.read_value[i32]() catch _ { return 1 }
    io.println(n * 2)
    0
}
```

**Output**

```text
42
```

Use `printf '21\n' | ./ava run answer.ava`. Bad input returns status 1.

#### Keep the remainder of a line

<!-- ava: run id=io/lines stdin=2%20caf%C3%A9 -->
```ava
import "std/io"

fn main() -> i32 {
    var input = io.stdin()
    let n = input.read_value[i32]() catch _ { return 1 }
    let rest = (input.next_line() catch _ { return 2 }) ?? ""
    io.println("{n}{rest}")
    0
}
```

**Output**

```text
2 café
```

Use `printf '2 café\n' | ./ava run answer.ava`. The token leaves its delimiter available.

#### Divide two integers

<!-- ava: run id=apps/calculator stdin=84%202 -->
```ava
import "std/io"

fn main() -> i32 {
    var input = io.stdin()
    let a = input.read_value[i32]() catch _ { return 1 }
    let b = input.read_value[i32]() catch _ { return 1 }
    if b == 0 { return 2 }
    io.println(a / b)
    0
}
```

**Output**

```text
42
```

Use `printf '84 2\n' | ./ava run answer.ava`. Compare `84 x` with `84 0`. Read `$?` immediately to distinguish status 1 from 2.

#### Use the error stream

<!-- ava: run id=io/error -->
```ava
import "std/io"

fn main() { io.eprintln("missing input") }
```

**Standard error**

```text
missing input
```

Redirect stdout to a file. The message stays on stderr.

#### Handle a partial write

A sink accepts two bytes, then asks us to wait. The caller has to know which bytes to retry.

<!-- ava: run id=io/partial -->
```ava
import "std/io" { ByteSink, buffered, ErrorKind }
import "std/io"

struct Device { accepted: usize = 0 }

impl ByteSink for Device {
    fn transfer(self: &mut Self, data: &[?]u8) -> Result[usize, ErrorKind] {
        if self.accepted > 0 { return Result.Err(ErrorKind.WouldBlock) }
        let n = if data.len() > 2 { 2usize } else { data.len() }
        self.accepted += n
        Result.Ok(n)
    }
}

fn main() -> i32 {
    var device = Device {}
    var storage: [8]u8 = 0
    var out = buffered(device, storage) catch _ { return 1 }
    out.write("ABCD") catch _ { return 2 }
    let delayed = out.flush().is_err()
    io.println(delayed, out.pending())
    0
}
```

**Output**

```text
true 2
```

The writer still holds CD. Retry the flush when the device becomes ready. Resending all four bytes could duplicate AB.

#### Flush a buffer

<!-- ava: run id=io/buffering -->
```ava
import "std/io" { Handle, buffered }

fn main() -> i32 {
    var storage: [8]u8 = 0
    var sink = Handle.STDOUT
    var out = buffered(sink, storage) catch _ { return 1 }
    out.write("42\n") catch _ { return 2 }
    out.flush() catch _ { return 3 }
    0
}
```

**Output**

```text
42
```

A successful write can leave bytes pending. The [partial write](#handle-a-partial-write) above shows why checking the flush matters.

#### Pass an argument and an environment value

<!-- ava: run id=process/input arg=Ava env=GREETING:Hi -->
```ava
import "std/process"
import "std/io"

fn main(ctx: &process.Context) -> i32 {
    let name = ctx.args.text(0) catch _ { return 1 }
    let prefix = (ctx.env.text("GREETING") catch _ { return 2 }) ?? "Hello"
    io.println("{prefix}, {name}!")
    0
}
```

**Output**

```text
Hi, Ava!
```

Run `GREETING=Hi ./ava run answer.ava -- Ava`. Omit the environment setting to use the default.

### Run another program

Pass the context, the executable path and an array of arguments. The child inherits the environment. These examples use common macOS and Linux utilities. A program launched this way has your permissions. Use programs and arguments you trust.

#### Inspect a nonzero status

<!-- ava: run id=process/run -->
```ava
import "std/process"
import "std/io"
import "std/strings" { from_utf8 }

fn main(ctx: &process.Context) -> i32 {
    let status = process.run(ctx, "/usr/bin/false", [""]) catch _ { return 1 }
    if status == process.Status.Exited(1) { io.println("exited with 1") }
    0
}
```

**Output**

```text
exited with 1
```

The utility ignores its argument. For no arguments, bind `let args: [0]str = []`. The child uses the parent’s streams.

#### Read the bytes a child wrote

<!-- ava: run id=process/capture -->
```ava
import "std/process"
import "std/io"
import "std/strings" { from_utf8 }
import "std/memory" { AppAllocator }

fn main(ctx: &process.Context) -> i32 with (allocator: &mut AppAllocator) {
    let reply = process.capture(ctx, "/usr/bin/printf", ["%s\n", "two words"], limit = 128) catch _ { return 1 }
    if not reply.status.success() { return 2 }
    let out = from_utf8(reply.stdout[..reply.written]) catch _ { return 3 }
    let err = from_utf8(reply.stderr[..reply.errors]) catch _ { return 4 }
    io.print(out)
    io.eprint(err)
    0
}
```

**Output**

```text
two words
```

Only the two used prefixes contain output. Check each as UTF-8 if text is expected. `stdin` defaults to empty input followed by EOF. Set `cwd` or `timeout_ms` by name.

#### Recognise a failed launch

<!-- ava: run id=process/missing -->
```ava
import "std/process"
import "std/io"
import "std/strings" { from_utf8 }

fn main(ctx: &process.Context) -> i32 {
    let args: [0]str = []
    let result = process.run(ctx, "./missing-ava-child", args)
    if result == Result.Err(process.Failure.Launch) { io.println("could not start") }
    0
}
```

**Output**

```text
could not start
```

Use `capture_bytes` for raw input. A timeout and an output limit are distinct from a failed launch.

### Files and stored data

#### Read a short UTF-8 file

<!-- ava: run id=files/read file=input:caf%C3%A9 -->
```ava
import "std/fs"
import "std/io"
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    let text = fs.read_text("input", limit = 5) catch _ { return 1 }
    io.println(text.as_str())
    0
}
```

**Output**

```text
café
```

Create `input` with `printf café > input` in an empty directory. A trailing newline would be a sixth byte.

#### Handle a missing path

<!-- ava: run id=files/missing -->
```ava
import "std/fs"
import "std/io"
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    let text = fs.read_text("missing", limit = 5) catch _ {
        io.println("unavailable")
        return 0
    }
    io.println(text.as_str())
    0
}
```

**Output**

```text
unavailable
```

The catch handles every read failure here. Inspect `err.kind()` in a named catch to distinguish missing files.

#### Count entries in an empty directory

<!-- ava: run id=files/directory -->
```ava
import "std/fs"
import "std/io"

fn main() -> i32 {
    fs.create_dir("trial") catch _ { return 1 }
    var entries = fs.read_dir("trial") catch _ { return 2 }
    io.println(entries.next().is_none())
    drop(entries)
    fs.remove_dir("trial") catch _ { return 3 }
    0
}
```

**Output**

```text
true
```

Run each file example in an empty working directory. This one removes the directory it just created.

#### Preserve the first report

<!-- ava: run id=files/replace -->
```ava
import "std/io"
import "std/fs"
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    fs.write_new("result", "old".as_bytes()) catch _ { return 1 }
    let _ = fs.write_new("result", "new".as_bytes())
    let text = fs.read_text("result", limit = 3) catch _ { return 2 }
    io.println(text.as_str())
    0
}
```

**Output**

```text
old
```

The second exclusive installation fails. Use `fs.replace_file` when replacement is intentional.

#### Intern a normalised spelling

<!-- ava: eval id=names/intern -->
```ava
import "std/intern" { StringInterner }
import "std/unicode"
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    var names = StringInterner.init()
    let key = unicode.nfc("e\u{301}") catch _ { return -1 }
    let _ = names.intern(key.as_str()) catch _ { return -2 }
    let _ = names.intern("é") catch _ { return -3 }
    names.len() as i32
}
```

**Return value**

```text
1
```

#### Borrow a byte range

A packet begins with two header bytes. Read the following three bytes without allocating a copy.

<!-- ava: run id=encoding/span -->
```ava
import "std/io"
import "std/bytes" { ByteSpan }

fn main() -> i32 {
    let packet: [5]u8 = [1, 3, 20, 40, 60]
    let body = ByteSpan.new(packet, 2..5) ?? { return 1 }
    io.println(body.len(), body.get(0) ?? 0, body.get(2) ?? 0)
    0
}
```

**Output**

```text
3 20 60
```

The first payload byte has index zero in the span. Try a range ending at 6. The constructor then returns `Option.None`.

#### Store compact integers in a byte budget

A packed list limits the encoded bytes. Larger integers can use more than one slot in that budget.

<!-- ava: run id=encoding/packed -->
```ava
import "std/io"
import "std/packed"

fn main() -> i32 {
    var offsets = packed.FixedList[u32, 6].init()
    for n in [1u32, 127, 128, 300] {
        offsets.append(n) catch _ { return 1 }
    }
    let last = offsets.try_get(3) catch _ { return 2 }
    io.println(offsets.len(), offsets.byte_len(), last ?? 0)
    io.println(offsets.append(0).is_err())
    0
}
```

**Output**

```text
4 6 300
true
```

The four values occupy one, one, two and two bytes. Compare `fixed.List[u32, 6]`, which has room for six integers regardless of their encoded size.

#### Write and read a compact integer

<!-- ava: eval id=bytes/encoding -->
```ava
import "std/memory" { Arena, Buffer }
import "std/encoding"

fn main() -> i32 {
    var bytes: [32]u8 = 0
    var a = Arena.new(bytes)
    var buf = Buffer[u8].init(a)
    buf.reserve(8) catch _ { return -1 }
    buf.append_encoded(42u32) catch _ { return 1 }
    var input = encoding.reader(buf.as_view())
    (input.read[u32]() catch _ { return 2 }) as i32
}
```

**Return value**

```text
42
```

#### Keep the prefix after a failed read

<!-- ava: eval id=bytes/packed -->
```ava
import "std/encoding"

fn main() -> i32 {
    let bytes: [2]u8 = [42, 172]
    var input = encoding.reader(bytes)
    let first = input.read[u32]() catch _ { return -1 }
    if input.read[u32]().is_ok() or input.position() != 1 { return -2 }
    first as i32
}
```

**Return value**

```text
42
```

The second integer needs another byte. A failed read keeps the cursor at the start of that integer.

### Count words in a file

Save this complete program as `words.ava`. Prepare `input` with `printf "red blue red green blue" > input`. Run `./ava run words.ava -- input`. The table owns each distinct key. The rows keep offsets into the live text.

#### Order the results by count and then spelling

<!-- ava: run id=apps/words arg=input file=input:red%20blue%20red%20green%20blue -->
```ava
import "std/fs"
import "std/io"
import "std/process" { Arguments }
import "std/memory" { AppAllocator, Allocator }
import "std/collections" { HashMap, List }
import "std/strings" { String }
import "std/order" { Order, Ordering }

struct Row { start: usize, end: usize, count: usize }

fn space(b: u8) -> bool { b == 32 or (b >= 9 and b <= 13) }

fn report[A: Allocator](text: str) -> i32 with (allocator: &mut A) {
    let bytes = text.as_bytes()
    var positions = HashMap[String, usize].init()
    var rows = List[Row].init()
    var i = 0usize
    while i < bytes.len() {
        if space(bytes[i]) { i += 1; continue }
        let start = i
        while i < bytes.len() and not space(bytes[i]) { i += 1 }
        let word = text.slice_bytes(start..i) catch _ { return 3 }
        match positions.get_by(word) {
            Option.Some(k) -> { rows[k].count += 1 },
            Option.None -> {
                let key = String.from_str(word) catch _ { return 4 }
                let _ = positions.put(key, rows.len()) catch _ { return 4 }
                rows.append(Row { start, end = i, count = 1 }) catch _ { return 4 }
            },
        }
    }
    // Once sorting begins, the positions in the table are no longer useful.
    drop(positions)
    let compare = fn(a: &Row, b: &Row) -> Ordering {
        if a.count != b.count { return b.count.compare(a.count) }
        let data = text.as_bytes()
        var p = a.start
        var q = b.start
        while p < a.end and q < b.end {
            if data[p] != data[q] { return data[p].compare(data[q]) }
            p += 1
            q += 1
        }
        (a.end - p).compare(b.end - q)
    }
    rows.sort_with(compare)
    for row in rows {
        let word = text.slice_bytes(row.start..row.end) catch _ { return 3 }
        io.println(word, row.count)
    }
    0
}

fn main(args: &Arguments) -> i32 with (allocator: &mut AppAllocator) {
    if args.len() != 1 { return 1 }
    let path = fs.Path.from_bytes(args[0].bytes()) catch _ { return 1 }
    let content = fs.read_text(path, limit = 65536) catch err {
        match err.cause {
            fs.Problem.Text(_) -> { io.eprintln("invalid text"); return 3 },
            fs.Problem.Limit(_) -> { io.eprintln("input too long"); return 5 },
            _ -> { io.eprintln("cannot read file"); return 2 },
        }
    }
    report(content.as_str())
}
```

**Output**

```text
blue 2
red 2
green 1
```

Replace the input with a single word and omit the final newline. The last word still counts.

#### Read an empty file

<!-- ava: run id=apps/empty file=input: -->
```ava
import "std/fs"
import "std/io"
import "std/memory" { AppAllocator }

fn main() -> i32 with (allocator: &mut AppAllocator) {
    let text = fs.read_text("input", limit = 0) catch _ { return 1 }
    io.println(text.as_str().byte_len())
    0
}
```

**Output**

```text
0
```

Create an empty `input` first. The word counter above prints no rows on that input.

### Imports and generic functions

Keep this line in `math.ava` next to `answer.ava` for the next two programs.

<!-- ava: fixture id=modules/math -->
```ava
pub fn twice(x: i32) -> i32 { x * 2 }
```

#### Call a public function from a neighbouring file

<!-- ava: eval id=modules/add file=math.ava:@modules/math -->
```ava
import "./math.ava"

fn main() -> i32 { math.twice(21) }
```

**Return value**

```text
42
```

Remove `pub` from `math.ava`. Run the same client again.

#### Check the module boundary

<!-- ava: reject id=modules/private file=math.ava:fn%20twice%28x%3A%20i32%29%20-%3E%20i32%20%7B%20x%20%2A%202%20%7D%0A at=3:25 -->
```ava
import "./math.ava"

fn main() -> i32 { math.twice(21) }
```

**Diagnostic**

```text
private name 'twice'
```

Restore `pub` to let clients call the function.

#### Import a library function

<!-- ava: eval id=math/factorial -->
```ava
import "std/math" { factorial }

fn main() -> i32 {
    factorial(5)
}
```

**Return value**

```text
120
```

#### Infer a type from an argument

<!-- ava: eval id=generics/functions -->
```ava
fn identity[T](x: T) -> T { x }

fn main() -> i32 {
    identity(42)
}
```

**Return value**

```text
42
```

Write `identity[u8](42)` when the width matters.

#### Compute a default from the type argument

<!-- ava: eval id=generics/structure -->
```ava
struct Item[T] { value: T, bytes: usize = size_of[T]() }

fn main() -> i32 {
    let a = Item[u16] { value = 42 }
    let b = Item[u16] { value = 42, bytes = 40 }
    (a.bytes + b.bytes) as i32
}
```

**Return value**

```text
42
```

#### Compare active payloads

<!-- ava: eval id=generics/enums -->
```ava
@derive(Equal)
enum Pick[T] { First(T), Second(T) }

fn main() -> i32 {
    let a = Pick.First(42)
    if a == Pick.First(42) { return 42 }
    0
}
```

**Return value**

```text
42
```

Use `Pick.Second(42)` on the right. The tag changes and the comparison fails.

#### Supply a length explicitly

<!-- ava: eval id=generics/arguments -->
```ava
fn fill[const N: usize](x: i32) -> [N]i32 { let row: [N]i32 = x; row }

fn main() -> i32 {
    let a = fill[3](14)
    a[0] + a[1] + a[2]
}
```

**Return value**

```text
42
```

#### Override a contextual argument for one call

<!-- ava: eval id=context/provider -->
```ava
fn cost(n: i32) -> i32 with (rate: i32) { n * rate }

fn main() -> i32 {
    with (let rate = 2) {
        let a = cost(10)
        let b = cost(1) with (rate = 4)
        a + b + cost(9)
    }
}
```

**Return value**

```text
42
```

### Traits and operators

#### Use a Unicode name

<!-- ava: eval id=traits/names -->
```ava
fn जोड़(left: i32, right: i32) -> i32 { left + right }

fn main() -> i32 {
    let Δinput = 20
    let café = 22
    let ℘ = जोड़(Δinput, café)
    if ℘ ≥ 42 and ℘ ≤ 42 and ℘ ≠ 0 { ℘ } else { 0 }
}
```

**Return value**

```text
42
```

Identifier lookup recognises equivalent composed and decomposed spellings. The diagnostic keeps the original source.

#### Give two symbols different precedence

<!-- ava: eval id=traits/operator -->
```ava
fn main() -> i32 {
    2 ⊕ 4 ⊗ 10
}

trait Combine {
    type Output
    @operator("+^")
    @operator("⊕")
    @operator("⊕⊕")
    @operator("⊗+")
    fn combine(self: Self, right: Self) -> Self.Output
}

impl Combine for i32 {
    type Output = i32
    fn combine(self: Self, right: Self) -> Self.Output { self + right }
}

trait Multiply {
    type Output
    @operator("⊗", precedence = .multiplicative)
    fn multiply(self: Self, right: Self) -> Self.Output
}

impl Multiply for i32 {
    type Output = i32
    fn multiply(self: Self, right: Self) -> Self.Output { self * right }
}
```

**Return value**

```text
42
```

Multiplication binds first. Group `(2 ⊕ 4) ⊗ 10` to get 60. In a companion checkout, try `./ava eval examples/operators/geometry/main.ava`. It imports the operator and uses both `+` and `⊕` on points. The result is 42.

#### Select an associated result by its input

<!-- ava: eval id=traits/bounds -->
```ava
struct Vec2 { x: i32, y: i32 }

trait Mul[Right] {
    type Output
    fn mul(self: Self, rhs: Right) -> Self.Output
}

impl Mul[i32] for Vec2 {
    type Output = Self
    fn mul(self: Self, rhs: i32) -> Vec2 {
        Vec2 { x = self.x * rhs, y = self.y * rhs }
    }
}

impl Mul[Vec2] for Vec2 {
    type Output = i32
    fn mul(self: Self, rhs: Vec2) -> i32 {
        self.x * rhs.x + self.y * rhs.y
    }
}

fn both[T: Mul[i32] + Mul[Vec2] + Copy](v: T, w: Vec2)
    -> (Mul[i32, Self = T].Output, Mul[Vec2, Self = T].Output)
{
    (Mul[i32, Self = T].mul(v, 2), Mul[Vec2, Self = T].mul(v, w))
}

fn main() -> i32 {
    let v = Vec2 { x = 3, y = 4 }
    let w = Vec2 { x = 4, y = 6 }
    let (scaled, dot) = both(v, w)
    scaled.x + dot
}
```

**Return value**

```text
42
```

The same receiver has a scaling operation and a dot product. The right operand determines the result type.

#### Use one trait for nested values

<!-- ava: eval id=traits/points -->
```ava
trait Points { fn points(self: &Self) -> i32 }
impl Points for i32 { fn points(self: &Self) -> i32 { self } }
impl Points for bool { fn points(self: &Self) -> i32 { if self { 2 } else { 0 } } }
impl[const N: usize, T: Points] Points for [N]T {
    fn points(self: &Self) -> i32 {
        var result = 0
        for i in 0usize..N {
            result += self[i].points()
        }
        result
    }
}
impl[T: Points...] Points for (T...) {
    fn points(self: &Self) -> i32 {
        var n = 0
        const for item in self { n += item.points() }
        n
    }
}
fn main() -> i32 {
    let pair = ([19, 21], true)
    let triple = (10, true, 30)
    if triple.points() != 42 { return 1 }
    pair.points()
}
```

**Return value**

```text
42
```

The array rule removes one dimension. The tuple rule borrows each field with its own type.

#### Spot an overlapping implementation

<!-- ava: reject id=traits/overlap at=18:6 -->
```ava
trait Points { fn points(self: &Self) -> i32 }
impl Points for i32 { fn points(self: &Self) -> i32 { self } }
impl Points for bool { fn points(self: &Self) -> i32 { if self { 2 } else { 0 } } }
impl[const N: usize, T: Points] Points for [N]T {
    fn points(self: &Self) -> i32 {
        var result = 0
        for i in 0usize..N {
            result += self[i].points()
        }
        result
    }
}
fn main() -> i32 {
    let scores = [19, 21]
    let flags = [true, false]
    scores.points() + flags.points()
}
impl Points for [3]i32 { fn points(self: &Self) -> i32 { 0 } }
```

**Diagnostic**

```text
duplicate implementation for this trait and type
```

The general implementation already covers three integers. Keep one rule or give the specialised behaviour a separate name.

### Packs and constant loops

#### Forward a borrowed pack

<!-- ava: eval id=packs/score -->
```ava
trait Points { fn points(self: &Self) -> i32 }
impl Points for i32 { fn points(self: &Self) -> i32 { self } }
impl Points for bool { fn points(self: &Self) -> i32 { if self { 2 } else { 0 } } }
fn score[T: Points...](values: &T...) -> i32 {
    var total = 0
    const for item in values {
        let n = item.points()
        if n == 0 { continue }
        if n < 0 { break }
        total += n
    }
    total
}
fn relay[T: Points...](values: &T...) -> i32 { score(values...) }
fn sum(values: i32...) -> i32 {
    var total = 0
    for item in values { total += item }
    total
}
fn main() -> i32 {
    let a = relay(10, true, 11)
    let b = score(0, 10, -1, 400)
    sum(a, b, score(), 9)
}
```

**Return value**

```text
42
```

#### Visit a borrowed pair

<!-- ava: eval id=packs/tuple -->
```ava
trait Points { fn points(self: &Self) -> i32 }
impl Points for i32 { fn points(self: &Self) -> i32 { self } }
impl Points for bool { fn points(self: &Self) -> i32 { if self { 2 } else { 0 } } }
fn total(values: &(i32, bool)) -> i32 {
    var result = 0
    const for item in values {
        result += item.points()
    }
    result
}
fn main() -> i32 {
    let pair = (40, true)
    total(pair)
}
```

**Return value**

```text
42
```

#### Use a constant width inside an array type

<!-- ava: eval id=constants/widths -->
```ava
const WIDTHS: [3]usize = [2, 4, 8]

fn sum[const N: usize](row: &[N]i32) -> i32 {
    var result = 0
    for value in row {
        result += value
    }
    result
}
fn main() -> i32 {
    var result = 0
    const for n in WIDTHS {
        let row: [n]i32 = 3
        result += sum(row)
    }
    result
}
```

**Return value**

```text
42
```

Each width supplies a different type. The three sums are 6, 12 and 24.

#### Try a runtime array instead

<!-- ava: reject id=constants/runtime at=3:20 -->
```ava
fn main() -> i32 {
    let a = [2, 4]
    const for x in a { return x }
    0
}
```

**Diagnostic**

```text
const for needs a tuple parameter, pack or preceding constant array literal
```

Use `for` for runtime data. Use a preceding module constant when the elements must determine types.

### Formatting values

#### Choose display or diagnosis

<!-- ava: run id=fmt/adapters -->
```ava
import "std/fmt" { Formatter, FormatError, Display, Debug, debug }
import "std/io"
struct Private { secret: i32 }
impl Debug for Private {
    fn inspect(self: &Self, out: &mut Formatter) -> Result[void, FormatError] {
        out.write("<hidden>")
    }
}
@derive(Debug)
struct Span { start: i32, end: i32 }
impl Display for Span {
    fn display(self: &Self, out: &mut Formatter) -> Result[void, FormatError] {
        out.write("[")?
        self.start.display(out)?
        out.write(", ")?
        self.end.display(out)?
        out.write(")")
    }
}
fn main() {
    let span = Span { start = 22, end = 40 }
    io.println(span, debug(span))
}
```

**Output**

```text
[22, 40) Span { start: 22, end: 40 }
```

#### Keep a private field hidden

<!-- ava: run id=traits/derive -->
```ava
import "std/fmt" { Formatter, FormatError, Display, Debug, debug }
import "std/io"
struct Private { secret: i32 }
impl Debug for Private {
    fn inspect(self: &Self, out: &mut Formatter) -> Result[void, FormatError] {
        out.write("<hidden>")
    }
}
@derive(Debug)
struct Row { id: i32, secret: Private }
fn main() {
    let row = Row { id = 42, secret = Private { secret = 90 } }
    io.println(debug(row))
}
```

**Output**

```text
Row { id: 42, secret: <hidden> }
```

### Check a function

<!-- ava: test id=testing/equality -->
```ava
import "std/testing" { assert_eq }

fn twice(n: i32) -> i32 { n * 2 }

test "double" { assert_eq(twice(21), 42) }
```

**Tests**

```text
1 passed
```

Run `./ava test answer.ava`. Change the expected value to 41 to see the failure.

#### Check a repeatable property

<!-- ava: test id=testing/property -->
```ava
import "std/testing" { check_property }

fn generate(state: u32) -> (u32, u32) { (state + 1, state % 10) }
fn digit(n: u32) -> bool { n < 10 }

test "digits" {
    check_property(generate, digit, cases = 10, seed = 31u32)
}
```

**Tests**

```text
1 passed
```

Change `n < 10` to `n < 9` and replay with the same seed.

#### Check the slope of a square

<!-- ava: eval id=numeric/gradient -->
```ava
import "std/diff" { Graph, Error }

fn slope() -> Result[f32, Error] {
    var g = Graph[2].init()
    let x = g.input(0)?
    let square = g.mul(x, x)?
    var grad: [1]f32 = 0.0
    let p = [21.0]
    let _ = g.value_and_grad(square, p, grad)?
    Result.Ok(grad[0])
}

fn main() -> i32 {
    let derivative = slope() catch _ { return -1 }
    derivative as i32
}
```

**Return value**

```text
42
```

The derivative of x² at 21 is 42. Both inputs to multiplication refer to the same node. Both paths contribute.

#### Try a call with a precondition

<!-- ava: eval id=contracts/checked -->
```ava
fn divides(n: u32, d: u32) -> bool {
    d != 0 and n % d == 0
}
fn quotient(n: u32, d: u32) -> u32
    requires divides(n, d)
    ensures result * d == n
{
    n / d
}
fn main() -> i32 {
    if quotient.checked(84, 0).is_err() { quotient(84, 2) as i32 } else { 0 }
}
```

**Return value**

```text
42
```

With zero the checked call returns an error before division. The second call has a valid divisor.

#### Check a C-compatible layout

<!-- ava: check id=boundary/layout -->
```ava
@repr("c")
struct Point { x: i32, y: i32 }

fn main() -> i32 {
    if size_of[Point]() == 8 { 42 } else { 0 }
}
```

**Check**

```text
check ok
```

Use `eval` on this example to test the actual size on the target.

#### Keep the pointed-to integer live

<!-- ava: check id=boundary/pointer -->
```ava
import "std/ptr"

fn main() -> i32 {
    var value = 40
    let p = ptr.from_mut(value)
    // The writable pointer refers to value for this operation.
    unsafe { *p += 2 }
    value
}
```

**Check**

```text
check ok
```

Raw access requires you to establish validity, lifetime and exclusive access yourself. Prefer a checked borrow for ordinary code.

### Standard library quick reference

Use `import "std/io"` to call `io.println`, or `import "std/sort" { binary_search }` to bring a name into scope. The task links jump to worked examples in this guide.

| Try this | Module | What to remember |
|---|---|---|
| [Print a line](#hello-world) or [report an error](#use-the-error-stream) | `std/io` | `io.println` and `io.eprintln` write to different streams. [Flush](#flush-a-buffer) a buffered writer before returning. |
| [Read a number](#double-a-number) | `std/io` | Handle the result of `read_value[i32]()`. [The rest of the line](#keep-the-remainder-of-a-line) can include spaces. |
| [Inspect a value](#ask-for-every-element) | `std/fmt` | `preview` takes limits. `full` requests every element. |
| [Read a file](#read-a-short-utf-8-file) | `std/fs` | `fs.read_text` checks UTF-8 and enforces a byte limit. |
| [Read arguments](#pass-an-argument-and-an-environment-value) or [start a child](#run-another-program) | `std/process` | A launch failure and an ordinary nonzero exit require different checks. |
| [Borrow text](#borrow-text-from-a-string) | `std/strings` | Keep the owner alive while using `as_str()`. |
| [Normalise spelling](#choose-a-normal-form) | `std/unicode` | `unicode.nfc` can fail to allocate its result. |
| [Intern a name](#intern-a-normalised-spelling) | `std/intern` | Normalise before calling `intern` if those spellings should agree. |
| [Read a compact integer](#write-and-read-a-compact-integer) | `std/encoding` | `reader` borrows the input. Check the result of `read[u32]()`. |
| [Allocate a row](#allocate-an-array-with-a-runtime-length) | `std/array` | `array.filled` takes dimensions and a value. Handle allocation failure. |
| [Score two rows](#score-two-observations) | `std/numeric` | `matmul_into` and `add_axis_into` write to caller-supplied arrays. |
| [Count changed flags](#count-changed-flags) | `std/bits` | `hamming_distance` counts bit positions that differ. |
| [Borrow a packet](#borrow-a-byte-range) | `std/bytes` | `ByteSpan.new` checks a range against the source length. |
| [Pack integers](#store-compact-integers-in-a-byte-budget) | `std/packed` | The capacity of `FixedList` is measured in bytes. |
| [Supply storage](#handle-a-small-arena) | `std/memory` | `Arena.new` uses the bytes you supply. An allocation can fail. |
| [Store and look up values](#collections) | `std/collections` | `List`, `HashMap` and `HashSet` keep the allocator selected at construction. |
| [Recover a refused item](#recover-a-refused-item) | `std/collections/fixed` | `append_or_return` gives you the rejected item when the list is full. |
| [Break a tie](#order-the-results-by-count-and-then-spelling) | `std/order` | Compare the second field only if the first comparison finds equal values. |
| [Sort and search](#sort-and-search) | `std/sort` | Use the same ordering for `sort` and `binary_search`. |
| [Multiply and reduce](#multiply-and-reduce-arrays) | `std/math` | Use `math.matmul(a, b)` for fixed f32 matrices and `math.matmul_into(a, b, out)` for views. |
| [Replay a sample](#initialise-weights-and-replay-a-run) | `std/random` | `Rng.new(42)` starts a stream. Import `Sample` for array fills. |
| [Differentiate a loss](#differentiate-a-loss) | `std/nn` | `nn.cross_entropy` takes logits and a class index. |
| [Train a model](examples/numerical/model.ava) | `std/nn/optim` | Share one `Owners` issuer among interacting stores. Take a fresh revision for each update. |
| [Import a calculation](#import-a-library-function) | `std/math` | `factorial(5)` gives 120. |
| [Find a slope](#check-the-slope-of-a-square) | `std/diff` | `value_and_grad` writes into the gradient array you supply. |
| [Check a pointer](#keep-the-pointed-to-integer-live) | `std/ptr` | `ptr.from_mut` needs a live target for the duration of access. |
| [Check a function](#check-a-function) | `std/testing` | `assert_eq` takes the actual value first and the expected value second. |
| [Validate a benchmark](#check-a-benchmark-before-timing) | `std/benchmark` | `measure` takes the workload and its validation function. |

Use [the collection table](#collections) for stacks, queues, heaps, sets and lists. For fixed capacity, put the capacity last, as in `fixed.Queue[i32, 2]`.

### Measure and verify

The four optional exercises below are illustrations. The documentation checker counts them separately.

#### Check a benchmark before timing

<!-- ava: illustration id=testing/benchmark -->
```ava
import "std/benchmark" { measure }

fn square(x: i32) -> i32 { x * x }

bench "square" {
    measure(square, validate = fn() { square(7) == 49 })
}
```

Save this as `answer.ava` and run `./ava bench answer.ava --check`. On Linux x86-64 remove `--check` to run validation and measure the workload. A timing has no single expected value.

#### Count visits

<!-- ava: illustration id=tools/profile -->
```ava
fn twice(x: i32) -> i32 { x * 2 }

fn main() -> i32 {
    var total = 0
    for i in 0..7 { total += twice(i as i32) }
    total
}
```

Use `./ava eval answer.ava --profile counts.txt` with a fresh output path. Find the entry for `twice`. Change the upper bound to 8 and compare the counts.

#### State a condition on every input

<!-- ava: illustration id=tools/proof -->
```ava
pub fn before(i: i64, n: u64) -> bool
    ensures result == (i < 0 or (i as u64) < n)
{
    i < n
}

fn main() -> i32 { if before(-1, 0) { 42 } else { 0 } }
```

Try `./ava show proof answer.ava`. With `tools/verify.py` in the checkout and `z3-solver` installed for `python3`, `./ava verify answer.ava before` asks the solver about the stated condition. The proof concerns this function and its model.

#### Change an independent copy

<!-- ava: illustration id=tools/extract -->
```ava
fn main() -> i32 { 6 * 8 }
```

Extract `start/answer` as described below. Edit the copy to match this program. Evaluating it should give 48. The original example still gives 42.

### Commands

| From the repository root | What to expect |
|---|---|
| `./ava check answer.ava` | Check the source without running the application. |
| `./ava check --type answer.ava` | See the entry result type without running the body. |
| `./ava eval --type '6 * 7'` | Inspect an expression, including its type. |
| `./ava eval answer.ava` | Execute once and print the result, including unit. |
| `./ava run answer.ava` | Execute once and use the application’s status. |
| `./ava show ir answer.ava` | Inspect the instructions. |
| `./ava show asm answer.ava` | Read the target assembly. |
| `./ava build answer.ava` | Create a Linux x86-64 executable named `answer`. |
| `./ava build answer.ava -o result` | Name the executable `result`. On Linux x86-64 run `./result`. |

Use `--` before arguments for the application. Add `--profile FILE` before that separator to record interpreter counts in a new file. The profile records an integer. Unit maps to zero.

### Take the examples with you

From the companion root, choose new output paths. `test` executes trusted programs with the current user’s permissions. `extract` and `guide` only read the page and write copies.

```sh
./ava run tools/avadoc/main.ava -- test README.md --id start
./ava run tools/avadoc/main.ava -- test README.md
./ava run tools/avadoc/main.ava -- extract README.md -o lessons --id start/answer
./ava eval lessons/start.answer/answer.ava
./ava run tools/avadoc/main.ava -- guide README.md -o Ava.md
```

Look in the raw Markdown just above each example for `id=`. Use the complete name to select one case or the part before the slash for a group.

Use the compiler and library from the same checkout as this guide. The new integer conversions, `type_name` and `Result` fallback with `??` were added after v0.70.0. Keep the compiler and its `lib` directory too if you want to run the programs offline. To check or extract examples offline, also keep `tools/avadoc/` and the source page. You can give `test` and `extract` the exported `Ava.md` in place of `README.md`. The optional links to additional examples require a connection. The code is available under the MIT licence. Copyright 2026 Arun Sah.

<!-- ava:guide end -->

## Follow a lesson

Begin with the [preface](https://arunsah.com/building-a-compiler/preface/). Use [generics](#imports-and-generic-functions), [traits](#traits-and-operators) and [closures](#remember-a-running-total) above for the basics. For larger variants see the [generic](examples/generics/README.md), [trait](examples/traits/README.md) and [closure](examples/closures/README.md) directories. The [examples](examples/README.md) include [entry points](examples/execution/README.md), [program arguments](examples/process/README.md) and [profiles](examples/profiles/README.md). Try `./ava eval examples/sum-even.ava` and `./ava show ir examples/sum-even.ava` to follow the same calculation at two levels.

Use the [list of lesson checkpoints](https://arunsah.com/building-a-compiler/checkpoints.tsv) to find the code for a lesson. For example, `git switch --detach v0.4.0` selects Lesson 4. Rebuild the compiler when switching versions and use the matching library. From Lesson 6 through Lesson 60, `run` displays the result. Use `eval` for that purpose from Lesson 61 onward.

[Lesson 68](https://arunsah.com/building-a-compiler/can-we-trust-the-examples-in-our-documentation/) introduced the documentation verifier. Its [compiler and library](https://github.com/arunsah/building-a-compiler/tree/v0.68.0) are tagged `v0.68.0`. [Lesson 69](https://arunsah.com/building-a-compiler/using-the-language-we-built/) revisits the command line. [Lesson 70](https://arunsah.com/building-a-compiler/growing-an-allocator-without-moving-its-allocations/) puts the allocator to work comparing camera frames. Run [the small version](examples/growth/small.ava) before [the 4K example](examples/growth/camera.ava). The [epilogue](https://arunsah.com/building-a-compiler/epilogue/) looks back at what we built and asks how much of the compiler we can now write in Ava.

Building the compiler and running the guide need no Python. See [Optional tools](tools/README.md) for proof, build reuse, offline packages and table generation.

## Licence

The compiler, libraries and original examples are [MIT licensed](LICENSE). The generated Unicode tables use data covered by the [Unicode licence](https://www.unicode.org/license.txt). The [book has separate terms](https://arunsah.com/building-a-compiler/edition#book).
