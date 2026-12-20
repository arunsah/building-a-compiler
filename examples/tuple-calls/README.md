# Passing and returning composite values

Run these commands from the repository root after building the compiler. At the end of Section 6, `check` and `run` work for every example here. Native output and library interfaces for tuple signatures come later.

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
