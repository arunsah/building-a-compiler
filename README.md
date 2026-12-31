# Building a Compiler

This repository accompanies [Building a Compiler](https://arunsah.com/building-a-compiler/) by [Arun Sah](https://arunsah.com/). We build a compiler for Ava in C. You can use it to write and run Ava programs on macOS and Linux. It can also produce native executables for Linux x86-64.

## Run a program

Use a C17 compiler from the repository root. Keep `unicode_data.h` and `lib/` with the compiler sources. Leave the resulting `ava` executable beside `lib/`.

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava run examples/return-42.ava
```

The second command prints `42`. The interpreter shows the value returned by `main`. To see the instructions for a loop, try `./ava show ir examples/sum-even.ava`.

<!-- ava:guide begin -->

## A short guide to Ava

This guide uses the Lesson 60 compiler. Unless an example says otherwise, save it as `answer.ava` and run `./ava run answer.ava` from the repository root. Replace the file for each example. Use `./ava check answer.ava` to check a program without running it. A **diagnostic** marks a deliberate mistake.

| I want to… | Start here |
|---|---|
| Run a program | [First program](#your-first-program) · [Hello, World!](#hello-world) · [Commands](#commands) |
| Learn the basics | [Values and types](#values-and-types) · [Decisions and loops](#decisions-and-loops) · [Functions](#functions) |
| Work with data | [Arrays and views](#arrays-and-views) · [Text](#text) · [Structures](#structures) · [Enums and pattern matching](#enums-and-pattern-matching) |
| Handle missing values and errors | [Option](#arrays-and-views) · [Result](#return-an-error) |
| Use a library | [Collections](#collections) · [Sort and search](#sort-and-search) · [Standard library quick reference](#standard-library-quick-reference) |

### Your first program

<!-- ava: run id=start/answer -->
```ava
fn main() -> i32 {
    return 42
}
```

**Return value**

```text
42
```

`main` is the entry point. The arrow declares its result type, a signed 32-bit integer. The final expression can also supply the result. Try replacing the entire program with this one.

<!-- ava: run id=start/wide-status -->
```ava
fn main() -> i32 { 298 }
```

**Return value**

```text
298
```

The interpreter prints all three digits. A native Linux process exposes the low eight bits as its exit status, so 298 and 42 give the same status.

#### Hello, World!

Save this program as `hello.ava`. It writes a line to standard output and returns zero.

<!-- ava: native id=start/hello -->
```ava
import "std/io"

fn main() -> i32 {
    io.println("Hello, World!")
    0
}
```

Build it on either host with `./ava build hello.ava hello`. The output file must be new. If `hello` already exists, choose a fresh name in the build and run commands. Console output requires the native executable at this checkpoint. On Linux x86-64, run it with these commands.

```sh
chmod +x hello
./hello
```

**Output**

```text
Hello, World!
```

On macOS you can check the source with `./ava check hello.ava` and inspect the generated code with `./ava show asm hello.ava`. For the rest of the guide, switch back to `answer.ava`.

#### Finish without a number

<!-- ava: run id=start/unit -->
```ava
fn increment(n: &mut i32) -> void {
    n += 1
}

fn main() -> i32 {
    var answer = 41
    increment(answer)
    answer
}
```

**Return value**

```text
42
```

`void` means the helper returns unit, written `()`. The parameter `&mut i32` lets the helper change its caller’s variable. The entry point `main` still returns an `i32`.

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
fn main() -> i32 { 42 }
`````

**Check**

```text
check ok
```

The outer comment uses four backticks. The three inside it cannot close the comment.

#### Read a diagnostic

<!-- ava: reject id=start/diagnostic -->
```ava
fn main() -> i32 {
    let total = 42
    totla
}
```

**Diagnostic**

```text
unknown name 'totla'
```

Read the location first. Change the third line to `total`, then run the program.

### Values and types

#### Calculate a constant

<!-- ava: run id=values/constant -->
```ava
fn sum(n: i32) -> i32 {
    var total = 0
    for i in 1..=n { total += i }
    total
}

const LIMIT = sum(6)

fn main() -> i32 { LIMIT * 2 }
```

**Return value**

```text
42
```

`const` requires a value during compilation. Change 6 to 7 and predict the new total. The same function can process a runtime input.

#### Bind, shadow and update

<!-- ava: run id=values/bindings -->
```ava
fn main() -> i32 {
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

<!-- ava: reject id=bindings/immutable -->
```ava
fn main() -> i32 {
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

#### Choose a numeric type

| Task | Types |
|---|---|
| Signed arithmetic | `i8`, `i16`, `i32`, `i64`, `i128` |
| Unsigned counts and bit patterns | `u8`, `u16`, `u32`, `u64`, `u128` |
| Array lengths and signed strides | `usize`, `isize` |
| Floating-point calculations | `f32` by default, `f64` for more precision |

<!-- ava: run id=values/precision -->
```ava
fn main() -> i32 {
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

<!-- ava: run id=values/sign -->
```ava
fn main() -> i32 {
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

<!-- ava: run id=values/short-circuit -->
```ava
fn usable(n: i32) -> bool {
    n != 0 and 84 / n == 42
}

fn main() -> i32 {
    if not usable(0) and usable(2) { 42 } else { 0 }
}
```

**Return value**

```text
42
```

`and` stops on false. `or` stops on true. Reversing the two conditions in `usable` would attempt division by zero.

<!-- ava: run id=values/precedence -->
```ava
fn main() -> i32 {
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

### Decisions and loops

#### Choose a value

<!-- ava: run id=flow/maximum -->
```ava
fn main() -> i32 {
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

<!-- ava: run id=flow/countdown -->
```ava
fn main() -> i32 {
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

Change the initial value of `n` to zero and the body never runs.

#### Search until you have an answer

<!-- ava: run id=flow/search -->
```ava
fn main() -> i32 {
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

<!-- ava: run id=flow/range -->
```ava
fn main() -> i32 {
    var total = 0
    for n in 1i32..4 { total += n }
    for n in 1i32..=4 { total += n }
    total
}
```

**Return value**

```text
16
```

The suffix on `1i32` gives each loop an i32 item. With two untyped endpoints the item would be `usize`. The first range excludes 4. The second includes it.

<!-- ava: run id=flow/reverse -->
```ava
fn main() -> i32 {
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

<!-- ava: run id=flow/open -->
```ava
fn main() -> i32 {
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

<!-- ava: run id=flow/labels -->
```ava
fn main() -> i32 {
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

### Functions

#### Pass two values

<!-- ava: run id=functions/add -->
```ava
fn add(a: i32, b: i32) -> i32 { a + b }

fn main() -> i32 { add(19, 23) }
```

**Return value**

```text
42
```

#### Name an argument and accept a default

<!-- ava: run id=functions/default -->
```ava
fn affine(value: i32, scale: i32 = 2, offset: i32 = 0) -> i32 {
    value * scale + offset
}

fn main() -> i32 { affine(offset = 4, value = 19) }
```

**Return value**

```text
42
```

The labels select the arguments. Omitting `scale` supplies 2.

#### Return early and still clean up

<!-- ava: run id=functions/early -->
```ava
fn add(n: &mut i32, skip: bool) -> void {
    defer { n += 1 }
    if skip { return () }
    n += 40
}

fn main() -> i32 {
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

The mutable reference updates the caller’s variable. The deferred increment runs on both exits. Use `return ()` for an early exit from a function that returns unit.

#### Continue an expression on another line

<!-- ava: run id=functions/multiline -->
```ava
fn bump(n: &mut i32) -> void { n += 1 }

fn advance(n: &mut i32) -> void {
    return
        bump(n)
}

fn main() -> i32 {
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

<!-- ava: run id=functions/tuple -->
```ava
fn split(n: i32) -> (i32, i32) { (n / 10, n % 10) }

fn main() -> i32 {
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

<!-- ava: run id=functions/indirect -->
```ava
fn twice(n: i32) -> i32 { n * 2 }

fn apply(f: fn(i32) -> i32, x: i32) -> i32 { f(x) }

fn main() -> i32 { apply(twice, 21) }
```

**Return value**

```text
42
```

The parameter type describes what can be called. Pass another function with the same signature.

### Arrays and views

<!-- ava: run id=arrays/column -->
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

### Text

<!-- ava: run id=text/utf8 -->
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

### Structures

<!-- ava: run id=types/point -->
```ava
struct Point { x: i32, y: i32 }

impl Point {
    fn sum(self: &Self) -> i32 { self.x + self.y }
}

fn main() -> i32 {
    let point = Point { x = 19, y = 23 }
    point.sum()
}
```

**Return value**

```text
42
```

The fields belong to `Point`. The `impl` block supplies methods. The shared reference `&Self` lets `sum` read the point.

### Enums and pattern matching

<!-- ava: run id=types/reading -->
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

### Return an error

<!-- ava: run id=outcomes/digits -->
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

### Collections

<!-- ava: run id=collections/list -->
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

### Sort and search

<!-- ava: run id=ordering/search -->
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

### Standard library quick reference

Use `import "std/io"` to call `io.println`, or `import "std/sort" { binary_search }` to bring a name into scope. Each link opens examples in this repository.

| Task | Module | Try |
|---|---|---|
| Print text or report an error | [`std/io`](examples/formatting/README.md) | `io.println`, `io.eprintln` |
| Read lines and tokens | [`std/io`](examples/input/README.md) | [Reader examples](examples/input/reader.ava) |
| Work with files and paths | [`std/fs`](examples/filesystem/README.md) | [Directory inventory](examples/filesystem/inventory.ava) |
| Read arguments | [`std/process`](examples/process/README.md) | [Count arguments](examples/process/argc.ava) |
| Own UTF-8 text | [`std/strings`](examples/strings/README.md) | [Grow a string](examples/strings/growth.ava) |
| Supply storage | [`std/memory`](examples/memory/README.md) | `Arena.new`, `Box` |
| Allocate an array | [`std/array`](examples/allocated/README.md) | `array.filled` |
| Store and look up values | [`std/collections`](examples/collections/README.md) | `ArrayList`, `HashMap`, `HashSet` |
| Sort and search | [`std/sort`](examples/ordering/README.md) | `sort`, `binary_search`, `lower_bound` |
| Test a function | [`std/testing`](examples/testing/README.md) | `assert_eq` |

### Commands

| From the repository root | What to expect |
|---|---|
| `./ava check answer.ava` | Check the source without running the application. |
| `./ava run answer.ava` | Interpret the program and print the value returned by `main`. |
| `./ava show ir answer.ava` | Inspect the instructions. |
| `./ava show asm answer.ava` | Read the target assembly. |
| `./ava build answer.ava answer` | Create a Linux x86-64 executable. On that target, use `chmod +x answer` before running `./answer`. |
| `./ava test examples/ordering/search.ava` | Run the tests in one file. |

Use `--` before arguments for the application. To record interpreter counts in a new file, try `./ava run examples/sum-even.ava --profile sum.avp`.

<!-- ava:guide end -->

## Follow a lesson

Begin with the [preface](https://arunsah.com/building-a-compiler/preface/) or browse the [examples](examples/README.md). Lesson 1 contains example programs. The compiler starts in Lesson 2. Explore [generics](examples/generics/README.md), [traits](examples/traits/README.md), [closures](examples/closures/README.md) and [interpreter profiles](examples/profiles/README.md) in more detail.

Use the [checkpoint list](https://arunsah.com/building-a-compiler/first-edition/checkpoints.tsv) to find the code for a lesson. For example, `git switch --detach v0.4.0` selects Lesson 4. Rebuild the compiler when switching versions and use the matching library and instructions.

The compiler and these examples need no Python. See [Optional tools](tools/README.md) for verification, build reuse, offline packages and table generation.

## Licence

The compiler, libraries and original examples are [MIT licensed](LICENSE). The generated Unicode tables use data covered by the [Unicode licence](https://www.unicode.org/license.txt). The [book has separate terms](https://arunsah.com/building-a-compiler/edition#book).
