# Passing and returning composite values

Run these commands from the repository root after building the compiler. The single-file examples in this directory run in the interpreter and build for Linux x86-64. Sections 7–8 cover up to two payload words. Sections 9–11 extend native calls to wider tuples. For Sections 12–14, see [compiling tuple libraries](libraries/README.md).

```sh
./ava check examples/tuple-calls/decimal.ava
./ava eval examples/tuple-calls/decimal.ava
```

The result is 43. Try [join.ava](join.ava) to isolate the argument transfer and [div-rem.ava](div-rem.ava) to isolate the return. Both should also print 43.

## When do we read the pair?

Start with four examples that keep the tuple inside one function.

```sh
./ava eval examples/tuple-calls/scalar.ava
./ava eval examples/tuple-calls/named.ava
./ava eval examples/tuple-calls/saved.ava
./ava eval examples/tuple-calls/local-job.ava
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
./ava eval examples/tuple-calls/pair.ava
./ava eval examples/tuple-calls/pair-named.ava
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
./ava eval examples/tuple-calls/increment.ava
./ava eval examples/tuple-calls/flip.ava
./ava eval examples/tuple-calls/recursive.ava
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
./ava eval examples/tuple-calls/three-calls.ava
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
./ava eval examples/tuple-calls/with.ava
./ava eval examples/tuple-calls/through-value.ava
```

In [with.ava](with.ava), the three calls use a default, an explicit offset and a lexical provider. They return 42, 45 and 45, giving 132. Count the requests for the two defaults. Which default is requested only once?

[override.ava](override.ava) also returns 132. Remove the explicit offset in the inner block of a copy. The nearest provider has type `(i32, i32)`, so the checker rejects it even though the outer provider matches.

[through-value.ava](through-value.ava) returns 87. The function value retains the contextual parameter. It accepts an explicit offset or a matching provider. The declaration’s defaults are unavailable through the value. In [contextual.ava](contextual.ava), the function type supplies the types of both pairs to an anonymous function that returns 42.

## Can we return a pair in two registers?

```sh
./ava show asm examples/tuple-calls/div-rem.ava --no-prelude
./ava show asm examples/tuple-calls/decimal.ava --no-prelude
./ava eval examples/tuple-calls/saved-results.ava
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
./ava eval examples/tuple-calls/digits.ava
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
./ava eval examples/tuple-calls/skip-empty.ava
./ava eval examples/tuple-calls/split-context.ava
./ava eval examples/tuple-calls/mark.ava
./ava show asm examples/tuple-calls/mark.ava --no-prelude
```

[skip-empty.ava](skip-empty.ava) evaluates both increments before passing the singleton and the final integer. In [split-context.ava](split-context.ava) the nested pair spans `r9` and the stack. The forwarded `last` takes the next stack slot. Both programmes return 42.

In [mark.ava](mark.ava), constructing the pair of units increments `n` without using an argument location. The digit pair fits in `r8` and `r9`. The contextual argument takes the first stack slot and the interpreter prints 678. Keep `with (last = n)` on the same line as the closing parenthesis of the call. A newline there ends the call before `last` is supplied.

## Who provides space for a third result word?

```sh
./ava eval examples/tuple-calls/wide.ava
./ava show mir examples/tuple-calls/wide.ava --no-prelude
./ava show bytes examples/tuple-calls/wide.ava --no-prelude
```

In [wide.ava](wide.ava), `main` passes the address of its first result slot in `r10`. Find `lea r10, [rbp - 16]` in both `main` and `relay`. Each function has its own frame. Where does `relay` save the address it received before it asks `split` for another triple? Both full markers must survive for the programme to return 43.

| Try this file | What to follow | Result |
| --- | --- | ---: |
| [wide-saved.ava](wide-saved.ava) | Two calls to `relay` use different destinations in `main`. Read a digit from each. | 41 |
| [wide-paths.ava](wide-paths.ava) | An indirect call takes an early return or the final expression. Both produce a signed 64-bit marker. | 42 |
| [collect.ava](collect.ava) | Compare with [digits.ava](digits.ava). Returning three words leaves all six ordinary input registers available. | 678 |
| [wide-recursive.ava](wide-recursive.ava) | Each invocation saves its own destination. Follow the wrapped byte, the signed field and the large marker. | 42 |

For a native-only example, build [tuple-result.ava](../syscalls/tuple-result.ava) on Linux x86-64. The fourth syscall word reuses `r10`. Find the reload of the result address after `syscall`. The programme checks the full error code before returning 42. The interpreter reports an error if it reaches the Linux request.

## How far is the last word?

```sh
./ava show bytes examples/tuple-calls/boundary.ava --no-prelude
./ava show bytes examples/tuple-calls/offsets.ava --no-prelude
./ava show bytes examples/tuple-calls/distance.ava --no-prelude
```

In [boundary.ava](boundary.ava), compare `[r10 - 128]` with `[r10 - 136]`. The first store ends in `80`. The next needs `78 ff ff ff`. In [offsets.ava](offsets.ava) the caller already has sixteen occupied slots, so even the address of the first result word requires a four-byte displacement. In [distance.ava](distance.ava), pass all eighteen words back into a function and find the corresponding loads through `rdi`. Each programme returns 42.

## Which version of the argument arrives?

```sh
./ava eval examples/tuple-calls/snapshot.ava
./ava show ir examples/tuple-calls/snapshot.ava --no-prelude
./ava show asm examples/tuple-calls/snapshot.ava --no-prelude
```

In [snapshot.ava](snapshot.ava), find `%4` in `main`. It contains `(4, 3, 2)`. The second argument changes the local to `(9, 3, 2)` before the call. The address in `rdi` points to the saved first argument. Inside `observe`, follow the three reads through `rdi` into the callee’s private slots. The caller still sees 3 in the second field. The interpreter prints 44293.

On Linux x86-64 use [snapshot-check.ava](snapshot-check.ava) to check both full values before reporting a small exit status. Choose a fresh output path.

```sh
./ava build examples/tuple-calls/snapshot-check.ava snapshot-check --no-prelude
chmod +x snapshot-check
./snapshot-check
echo $?
```

Expect 42. In [same-input.ava](same-input.ava), both parameters start with the same tuple. The first parameter changes its private copy, so the sum is 22 + 20.

## Can both addresses travel in one call?

```sh
./ava show asm examples/tuple-calls/wide-stack.ava --no-prelude
./ava show asm examples/tuple-calls/relay.ava --no-prelude
./ava eval examples/tuple-calls/combine.ava
```

In [wide-stack.ava](wide-stack.ava), six scalars fill the argument registers. After establishing its frame, `finish` saves the output address from `r10` before reusing that register to fetch the input address. Find both loads of `r10`. Which one reads a positive offset from `rbp`?

| Value in `wide-stack.ava` | Caller | Callee after the prologue |
| --- | --- | --- |
| Address of `(7, 8, 9)` | `[rsp]` | `[rbp + 16]` |
| Final scalar, 10 | `[rsp + 8]` | `[rbp + 24]` |
| Address for `(10, 15, 30)` | `r10` | Saved at `[rbp - 192]` |

[relay.ava](relay.ava) makes an indirect call with the input address in `rdi` and the output address in `r10`. In [mixed.ava](mixed.ava) the callback and 18 occupy two registers, unit takes none, and `rdx` carries the address of the contextual triple. Both programmes and `wide-stack.ava` return 42.

In [combine.ava](combine.ava) only five scalars precede the triple. Its address fits in `r9` and the final argument travels through `[rsp]`. The caller ends with `(9, 3, 2)` and receives `(4, 12, 2)`. The interpreter prints 5293.

## What crosses the library boundary?

In [the library walkthrough](libraries/README.md), keep an old client object and change the provider. Compare a different tuple type, a different default and a different callback. Then try [exchanging the roles of two integers](libraries/score/reversed.ava) without changing the interface. Why does the old client now return 78?

Finally, link `div_rem`, `join` and `main` from three objects. Both paths through [the client](libraries/division/main.ava) give 43. Relink it with [a deliberately incorrect producer](libraries/division/wrong.ava). Does that answer tell us which pair `div_rem` returned?

## Which pairs give us 43?

Both (4, 3) and (3, 13) give 43 when we multiply the first field by 10 and add the second. [verify.ava](verify.ava) also checks the remainder bounds. It widens the operands before multiplying so the calculation cannot wrap back to 43 in `i32`.

```sh
./ava eval examples/tuple-calls/verify.ava --no-prelude
```

Expect 0. In a scratch copy replace the last `if` expression in `main` with `tested`, then with `missed`. The interpreter prints 65280 and 32640 respectively. The second number counts the deliberately altered pairs that still reconstruct the input. Keep the full comparisons in Ava when running natively. The exit status holds only the low byte.
