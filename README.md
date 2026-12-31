# Building a Compiler

This repository accompanies [Building a Compiler](https://arunsah.com/building-a-compiler/) by [Arun Sah](https://arunsah.com/). We build a compiler for Ava in C. You can use it to write and run Ava programs on macOS and Linux. It can also produce native executables for Linux x86-64.

## Run a program

Use a C17 compiler from the repository root. Keep `unicode_data.h` and `lib/` with the compiler sources. Leave the resulting `ava` executable beside `lib/`.

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava run examples/console/hello.ava
```

The second command prints `Hello, World!`. To make it your own, save the first program below as `answer.ava` and run `./ava run answer.ava`. Use the compiler built from this checkout. Earlier tags have their own commands.

<!-- ava:guide begin -->

## A short guide to Ava

Replace `answer.ava` with one complete program at a time. Use `./ava run answer.ava` to see what it writes, `./ava eval answer.ava` to also see its return value, and `./ava check answer.ava` to check it without running it. A **diagnostic** marks a deliberate mistake.

| I want to… | Start here |
|---|---|
| Run a program | [First program](#your-first-program) · [Hello, World!](#hello-world) · [Commands](#commands) |
| Learn the basics | [Values and types](#values-and-types) · [Decisions and loops](#decisions-and-loops) · [Functions](#functions) |
| Work with data | [Arrays and views](#arrays-and-views) · [Text](#text) · [Structures](#structures) · [Enums and pattern matching](#enums-and-pattern-matching) |
| Handle missing values and errors | [Option](#arrays-and-views) · [Result](#return-an-error) |
| Read and write | [Console input](#console-input) · [Check a function](#check-a-function) |
| Use a library | [Collections](#collections) · [Sort and search](#sort-and-search) · [Standard library quick reference](#standard-library-quick-reference) |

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

Change `World` to your name. The import makes the `io` module available. `println` adds a newline. A program that finishes without a number exits successfully.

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

### Collections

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

A successful write can leave bytes pending. [Force a partial transfer](examples/streams/progress.ava) to see how many reached the device.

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
| `./ava eval answer.ava` | Execute once and print the result, including unit. |
| `./ava run answer.ava` | Execute once and use the application’s status. |
| `./ava show ir answer.ava` | Inspect the instructions. |
| `./ava show asm answer.ava` | Read the target assembly. |
| `./ava build answer.ava answer` | Create a Linux x86-64 executable. On that target, use `chmod +x answer` before running `./answer`. |

Use `--` before arguments for the application. Add `--profile FILE` before that separator to record interpreter counts in a new file. The profile records an integer. Unit maps to zero.

<!-- ava:guide end -->

## Follow a lesson

Begin with the [preface](https://arunsah.com/building-a-compiler/preface/). Explore [generics](examples/generics/README.md), [traits](examples/traits/README.md) and [closures](examples/closures/README.md). The [examples](examples/README.md) include [entry points](examples/execution/README.md), [program arguments](examples/process/README.md) and [profiles](examples/profiles/README.md). Try `./ava eval examples/sum-even.ava` and `./ava show ir examples/sum-even.ava` to follow the same calculation at two levels.

Use the [checkpoint list](https://arunsah.com/building-a-compiler/first-edition/checkpoints.tsv) to find the code for a lesson. For example, `git switch --detach v0.4.0` selects Lesson 4. Rebuild the compiler when switching versions and use the matching library. At checkpoints through Lesson 60, `run` displays the result. Use `eval` for that purpose from Lesson 61 onward.

The compiler and these examples need no Python. See [Optional tools](tools/README.md) for proof, build reuse, offline packages and table generation.

## Licence

The compiler, libraries and original examples are [MIT licensed](LICENSE). The generated Unicode tables use data covered by the [Unicode licence](https://www.unicode.org/license.txt). The [book has separate terms](https://arunsah.com/building-a-compiler/edition#book).
