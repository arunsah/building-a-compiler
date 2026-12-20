# Passing and returning composite values

Run these commands from the repository root after building the compiler. Every example here runs in the interpreter and builds for Linux x86-64. At the end of Section 8 each native Ava argument and result can carry up to two scalar words. Wider transfers and separately compiled tuple interfaces come later.

```sh
./ava check examples/tuple-calls/decimal.ava
./ava run examples/tuple-calls/decimal.ava
```

The result is 43. Try [join.ava](join.ava) to isolate the argument transfer and [div-rem.ava](div-rem.ava) to isolate the return. Both should also print 43.

## When do we read the pair?

Start with four examples that keep the tuple inside one function.

```sh
./ava run examples/tuple-calls/scalar.ava
./ava run examples/tuple-calls/named.ava
./ava run examples/tuple-calls/saved.ava
./ava run examples/tuple-calls/local-job.ava
```

| Example | What to follow | Result |
| --- | --- | ---: |
| [scalar.ava](scalar.ava) | Read 4 and 3 before changing the first field to 9. | 439 |
| [named.ava](named.ava) | Evaluate the argument named `last` first. | 939 |
| [saved.ava](saved.ava) | Save the pair before either field is read. | 439 |
| [local-job.ava](local-job.ava) | Use the first field’s function type to check the addition in `u8`. | 4 |

Compare [pair.ava](pair.ava) with [pair-named.ava](pair-named.ava). Both pass one pair and one integer. In each listing, find the load that supplies the first argument of `observe`. Does it come before or after the second store?

```sh
./ava show eval-ir examples/tuple-calls/pair.ava --no-prelude
./ava show eval-ir examples/tuple-calls/pair-named.ava --no-prelude
./ava run examples/tuple-calls/pair.ava
./ava run examples/tuple-calls/pair-named.ava
```

The first call receives (4, 3) and 9 and returns 439. In the second, assigning 9 happens before reading the pair. The result is 939.

## Where does the pair go?

Use `--no-prelude` to keep the function names as short as they appear in the lesson.

```sh
./ava show ast examples/tuple-calls/decimal.ava --no-prelude
./ava show eval-ir examples/tuple-calls/decimal.ava --no-prelude
./ava show eval-ir examples/tuple-calls/keep.ava --no-prelude
```

In [decimal.ava](decimal.ava) follow the pair from `%4` in `div_rem` to `%2` in `main` and `%0` in `join`. In [twice.ava](twice.ava) find the first result again after the second call. In [increment.ava](increment.ava) find the store that gives the mutable parameter its own local.

In [keep.ava](keep.ava), compare the three parameters with the call.

```text
%4 = call.(i32, i32) @keep((), %0, %3)
```

The single unit uses no number. The pair of units has a number but holds no integers. The digits occupy two components. Try [empty.ava](empty.ava) to see why both additions must still execute. In [early.ava](early.ava), inspect `main` to find out why the call never appears.

## Which frame owns each pair?

```sh
./ava show ir examples/tuple-calls/increment.ava --no-prelude
./ava run examples/tuple-calls/increment.ava
./ava run examples/tuple-calls/flip.ava
./ava run examples/tuple-calls/recursive.ava
```

| Example | Follow the result | Result |
| --- | --- | ---: |
| [twice.ava](twice.ava) | Reconstruct 43 and 62 after both calls have returned. | 105 |
| [increment.ava](increment.ava) | Read the first two digits from the original pair and the last two from the updated pair. | 4353 |
| [flip.ava](flip.ava) | The second return copies cells 2 and 3 of `flip` into cells 4 and 5 of `main`. Why must the destination keep its own starting index? | 34 |
| [recursive.ava](recursive.ava) | Each invocation advances the first field by one until the counter reaches zero. | 42 |
| [keep.ava](keep.ava) | Only the third parameter has integer components. | 43 |
| [empty.ava](empty.ava) | Both additions run before the call. | 3 |
| [early.ava](early.ava) | The second field returns from `main` before the call. | 7 |

## Who supplies the types?

```sh
./ava show calls examples/tuple-calls/job-named.ava --no-prelude
./ava show calls examples/tuple-calls/returns.ava --no-prelude
./ava show eval-ir examples/tuple-calls/callback.ava --no-prelude
```

| Example | What to look for |
| --- | --- |
| [job-named.ava](job-named.ava) | The parameter `job` supplies the type of `x`. Compare with [local-job.ava](local-job.ava). |
| [returns.ava](returns.ava) | Find `add.u8` and `add.u16` in the evaluation IR. In a copy, remove the suffix from `9u8` and inspect the signature again. |
| [callback.ava](callback.ava) | A single indirect call takes one pair and returns another. |
| [default.ava](default.ava) | An omitted argument produces one default request for the function and its input together. |
| [nested.ava](nested.ava) | Compare `%7` and `%8` in `main`. Only one has the full type the indirect call expects. |

## What survives compile-time evaluation?

```sh
./ava show eval-ir examples/tuple-calls/three-calls.ava --no-prelude
./ava show ir examples/tuple-calls/three-calls.ava --no-prelude
./ava run examples/tuple-calls/three-calls.ava
```

In [three-calls.ava](three-calls.ava) the initialiser of `earlier` contains two calls. Find them in the first listing. In the second, `main` still contains two direct and two indirect calls. All three calculations agree on 43.

Try `show ir` with each of these files. Count the tuple constructors in `main`. For each row the function that produced `PARTS` runs once during compilation.

| Example | What `main` uses | Constructors | Result |
| --- | --- | ---: | ---: |
| [constant.ava](constant.ava) | Two separate reads of `PARTS` | 2 | 42 |
| [one-read.ava](one-read.ava) | Two projections from a single local binding | 1 | 42 |
| [total.ava](total.ava) | A sum computed entirely in `TOTAL` | 0 | 42 |
| [make.ava](make.ava) | `TOTAL` and one field of `PARTS` | 1 | 62 |
| [answer.ava](answer.ava) | The final integer saved in `ANSWER` | 0 | 62 |

```sh
./ava show ir examples/tuple-calls/make.ava --no-prelude
./ava show ir examples/tuple-calls/answer.ava --no-prelude
```

In both versions, follow the requests from `TOTAL` to `PARTS` and then to the default of `make.p`. The second listing contains only the literal 62 and a return.

[branch.ava](branch.ava) returns 43. In a copy, change `false` to `true` and run `check`. The diagnostic points to the division and names the constant being evaluated.

## Where did the contextual pair come from?

```sh
./ava show eval-ir examples/tuple-calls/with.ava --no-prelude
./ava run examples/tuple-calls/with.ava
./ava run examples/tuple-calls/through-value.ava
```

In [with.ava](with.ava), the three calls use a default, an explicit offset and a lexical provider. They return 42, 45 and 45, giving 132. Count the requests for the two defaults. Which default is requested only once?

[override.ava](override.ava) also returns 132. Remove the explicit offset in the inner block of a copy. The nearest provider has type `(i32, i32)`, so the checker rejects it even though the outer provider matches.

[through-value.ava](through-value.ava) returns 87. The function value retains the contextual parameter. It accepts an explicit offset or a matching provider. The declaration’s defaults are unavailable through the value. In [contextual.ava](contextual.ava), the function type supplies the types of both pairs to an anonymous function that returns 42.

## Can we return a pair in two registers?

```sh
./ava show asm examples/tuple-calls/div-rem.ava --no-prelude
./ava show asm examples/tuple-calls/decimal.ava --no-prelude
./ava run examples/tuple-calls/saved-results.ava
```

In `div_rem`, find the last two loads before the function restores `rsp`. Follow `rax` and `rdx` into the caller’s slots. In `decimal.ava`, find the loads into `rdi` and `rsi` before the call to `join`. In [saved-results.ava](saved-results.ava), the second call replaces both return registers. Which saved word supplies the 4 in 42?

| Example | What crosses the call | Result |
| --- | --- | ---: |
| [return-empty.ava](return-empty.ava) | No result words. Try `validate(0)` in a copy to see that the division still executes. | 42 |
| [return-byte.ava](return-byte.ava) | One byte extended to one word for a singleton tuple | 42 |
| [return-nested.ava](return-nested.ava) | A signed byte and an unsigned 16-bit integer after an empty field | 42 |
| [return-words.ava](return-words.ava) | Two words whose upper bits affect the checks | 42 |
| [return-job.ava](return-job.ava) | A function address and the byte to pass to it | 4 |
| [return-paths.ava](return-paths.ava) | One pair from an early return and another from the final expression | 42 |

## Where does the pair cross the register boundary?

```sh
./ava run examples/tuple-calls/digits.ava
./ava show target-ir examples/tuple-calls/digits.ava --no-prelude
./ava show asm examples/tuple-calls/digits.ava --no-prelude
```

[digits.ava](digits.ava) prints 678 in the interpreter. Count the seven arguments in the IR call and the eight words sent by `main`. The first six words use registers. The caller stores the last two at `[rsp]` and `[rsp + 8]`. After saving the previous frame pointer, `collect` reads the same words at `[rbp + 16]` and `[rbp + 24]`.

Move the pair one position each way. Each of these programmes checks all three digits and returns 42 on success.

| Leading words | First digit | Second digit | Last digit |
| --- | --- | --- | --- |
| [Four](registers.ava) | `r8` | `r9` | `[rsp]` |
| [Five](split.ava) | `r9` | `[rsp]` | `[rsp + 8]` |
| [Six](stack.ava) | `[rsp]` | `[rsp + 8]` | `[rsp + 16]` |

On Linux x86-64, build the middle example with a fresh output path. The shell would report only 166 for a programme returning 678 directly. [split.ava](split.ava) compares the complete answer inside Ava.

```sh
./ava build examples/tuple-calls/split.ava split --no-prelude
chmod +x split
./split
echo $?
```

Compare [split-indirect.ava](split-indirect.ava) with the direct call. Find the saved function address in the assembly. Does it consume an argument register? In [split-named.ava](split-named.ava), `last` is evaluated first but passed last. The three digits arrive as 2, 3 and 1. Both programmes return 42.

## Does an empty argument change the next location?

```sh
./ava run examples/tuple-calls/skip-empty.ava
./ava run examples/tuple-calls/split-context.ava
./ava run examples/tuple-calls/mark.ava
./ava show asm examples/tuple-calls/mark.ava --no-prelude
```

[skip-empty.ava](skip-empty.ava) evaluates both increments before passing the singleton and the final integer. In [split-context.ava](split-context.ava) the nested pair spans `r9` and the stack. The forwarded `last` takes the next stack slot. Both programmes return 42.

In [mark.ava](mark.ava), constructing the pair of units increments `n` without using an argument location. The digit pair fits in `r8` and `r9`. The contextual argument takes the first stack slot and the interpreter prints 678. Keep `with (last = n)` on the same line as the closing parenthesis of the call. A newline there ends the call before `last` is supplied.
