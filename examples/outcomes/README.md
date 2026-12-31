# Option and Result · Lesson 30

Run from the repository root. Start with the same two digits in three decoders.

```sh
./ava eval examples/outcomes/local.ava --no-prelude
./ava eval examples/outcomes/match.ava
./ava eval examples/outcomes/decoder.ava
```

Each prints `42`. In [local.ava](local.ava) change the arguments to `observe` in `main`. In [match.ava](match.ava) and [decoder.ava](decoder.ava) change the arguments to `decode`.

| Digits | Output | What happened |
| --- | ---: | --- |
| 4, 2 | 42 | Both digits are valid. |
| 0, 0 | 0 | Zero is a valid answer. |
| 12, 17 | 112 | The tens digit failed first. |
| 4, 17 | 217 | The ones digit failed. |

## Which Option did we import?

[api.ava](api.ava) re-exports the core declaration as `Maybe`. [digits.ava](digits.ava) uses that alias in its public signature. Both clients print `42`.

```sh
./ava show names examples/outcomes/client.ava
./ava show names examples/outcomes/shadow.ava --no-prelude
./ava eval examples/outcomes/shadow.ava --no-prelude
```

Compare `ops.option` with the entry for `Maybe` in each listing. [client.ava](client.ava) uses the automatic core import. [shadow.ava](shadow.ava) imports core explicitly and also declares its own `Option`. Change the type of `answer` to the local `Option[i32]` to see why matching names and fields are insufficient. The diagnostic points to both declarations. Restore the annotation before continuing.

## When does the work run?

```sh
./ava show ir examples/outcomes/match.ava
./ava show ir examples/outcomes/decoder.ava
```

Find `struct BadDigit` inside `checked`. The match constructs it on the missing path. The method call constructs it before entering `ok_or`, even for a valid digit. Inspect [the twelve core methods](../../lib/core/outcomes.ava) alongside the following examples.

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Error callback](callback.ava) | 42 | Replace `present.ok_or(0).map_err(make_error)` with `present.ok_or(make_error(0))`. The division now fails before entry to `ok_or`. |
| [Nested option](nested.ava) | 42 | Compare `map` with `and_then` when a present input contains an invalid digit. |
| [Checked arithmetic](arithmetic.ava) | 42 | Inspect `err()` to distinguish overflow from division by zero. Both calls to `ok()` produce `Option.None`. |
| [Unit and callbacks](unit.ava) | 42 | A successful unit result still calls the function passed to `map`. |
| [Score three inputs](score.ava) | 34 | Trace the two calls to `halve` and the two calls to the error handler. |

## Can a semicolon lose an error?

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Explicit discard](discard/explicit.ava) | 42 | Replace `let _ = save(false)` with `save(false);`. Then restore it and try `lookup();`. Both changes fail checking. |
| [Repeated wildcards](discard/repeat.ava) | 42 | Use `show typed` to find the single local binding in main and `show ir` to find both calls to save. |
| [Generic discard](discard/generic.ava) | 42 | Replace `is_ok()` with `ok()`. The checker identifies `value;` in the generic body and the call that supplied an Option. |

## Which operation failed?

[divide.ava](constructors/divide.ava) accepts the outcome of reading a divisor. Replace `Result.Ok(2)` with `Result.Err(IoError.Missing)` to get `1` or `Result.Ok(0)` to get `2`. In [copy.ava](constructors/copy.ava) the same `IoError.Denied` can arise twice. Passing `CopyError.Read` or `CopyError.Write` to `map_err` preserves where it happened.

All the constructor examples print `42`. Try these changes one at a time.

| Programme | Experiment |
| --- | --- |
| [Inferred error type](constructors/inferred.ava) | Write `Failure[IoError].Io` explicitly. Then try `Failure[bool].Io`. |
| [Outer generic function](constructors/outer.ava) | Follow `T` from `convert` to the input of `Failure.Io`. |
| [Later argument](constructors/later.ava) | Change `21i32` to `21u8` and cast the sum to `i32`. |
| [Partially known result](constructors/partial.ava) | Find the two different types that determine `Record[A, B]`. |
| [Tuple input](constructors/nested.ava) | Compare one tuple parameter with the two parameters in `later.ava`. |
| [Nested option](constructors/some.ava) | Try `a.map(Result.Ok)`. Which type argument is missing? |

## What runs on the missing or failed path?

Use `??` for an absent `Option` and `catch` for a failed `Result`. In [nested.ava](recovery/nested.ava), `Ok(None)` gives zero, `Err(7)` returns −7 immediately and `Ok(Some(42))` gives 42.

Compare each pair. Both forms of each example produce identical IR.

```sh
./ava show ir examples/outcomes/fallback/match.ava
./ava show ir examples/outcomes/fallback/chain.ava
./ava show ir examples/outcomes/recovery/match.ava
./ava show ir examples/outcomes/recovery/recover.ava
```

| Question | Option | Result |
| --- | --- | --- |
| Which operands run? | [Record each step](fallback/chain.ava) | [Recover twice](recovery/chain.ava) |
| Where does the addition belong? | [Group the fallback](fallback/precedence.ava) | [Move the closing brace](recovery/precedence.ava) |
| Which function returns early? | [Leave score](fallback/exit.ava) | [Leave the anonymous function](recovery/escape.ava) |
| What if the payload is unit? | [Count missing values](fallback/unit.ava) | [Handle a unit error](recovery/unit.ava) |
| Can we change the total? | [Move the addition](fallback/exercise.ava) (`112` → `113`) | [Replace the binding with `_`](recovery/exercise.ava) (`35` → `48`) |

The two exercises have the totals shown above. The other examples print `42`.

* For `Option`, [skip a division by zero](fallback/simple.ava), [follow the expected payload type](fallback/widths.ava) and [try leading dots](fallback/shorthand.ava) where the enum is already known.
* For `Result`, compare [a name with a wildcard](recovery/compare.ava), inspect [the scope of the error](recovery/shadow.ava) with `show typed` and [use catch as an identifier](recovery/identifier.ava).

### How many bytes were sent before the write failed?

[A partial write](recovery/partial-write.ava) models the results of two operations. Both can report `IoError.Denied`. A failed read returns through `map_err(CopyFailure.Read)?`. Only the write failure needs a count, so the `catch` block in `finish` combines the cause with the local `sent` value.

```sh
./ava eval examples/outcomes/recovery/partial-write.ava
```

The programme checks a failed read and a successful write before reporting 42 bytes sent. Change the count in `let failed = copy(Result.Ok(42), denied)` to 17 and run again. The output follows the count even though the cause stays the same.

## Which function returns?

A postfix `?` extracts the successful payload or returns the failure from the nearest function, including an anonymous function. An `Option` requires an `Option` result. A `Result` requires a `Result` with the same error type. The successful type can change. An incompatible callback result is a type error, even when the enclosing function could return that failure.

```sh
./ava eval examples/outcomes/propagation/decoder.ava
./ava show typed examples/outcomes/propagation/decoder.ava
./ava show ir examples/outcomes/decoder.ava
./ava show ir examples/outcomes/propagation/decoder.ava
```

Compare [the original decoder](decoder.ava) with [the two question marks](propagation/decoder.ava). Both produce the same IR. Try the four digit pairs from the opening table. For a stronger test, change the second call to `checked(1 / b, Place.Ones)?`. Calling `decode(12, 0)` still gives `112`. Calling `decode(4, 0)` now reaches the division.

All the examples below print `42` as supplied.

| Programme | Experiment |
| --- | --- |
| [Optional Boolean](propagation/option.ava) | Follow the conversion of an absent integer into an absent Boolean. Try returning the bare Boolean on success. |
| [Two optional layers](propagation/nested.ava) | Compare `(input?)?` with the single fallback operator `??`. Try returning `input?` directly. |
| [Unit success](propagation/unit.ava) | Compare `save(ok)?;` with `save(ok);` and `let _ = save(ok)`. Which one loses a failure deliberately? |
| [Error translation](propagation/errors.ava) | Remove `.map_err(classify)`. Matching layouts cannot establish which error each variant represents. |
| [Two sources of failure](propagation/divide.ava) | Compare the two constructor callbacks with [the explicit match](constructors/divide.ava). |
| [First error](propagation/exercise.ava) | Swap the declarations of x and y. The second call now reports 9 and the total rises to 44. |

### Where can propagation stop?

| Question | Programmes and observations |
| --- | --- |
| Does the caller continue? | [Call a callback twice](boundaries/callback.ava). Compare [its inferred result](boundaries/inferred.ava) and [two nested callbacks](boundaries/nested.ava). |
| Can a failure skip a function boundary? | Replace `value ?? 40` with `value?` in [the inner function](boundaries/boundary.ava). Compare [a helper that returns an Option](boundaries/helper.ava). |
| Which arguments run first? | Swap the first two [ordinary arguments](boundaries/arguments.ava) or the two [named contextual arguments](boundaries/context.ava). Each change exposes a zero divisor. |
| What must a generic function promise? | [Both inputs share E](boundaries/generic.ava). Give the result a separate error parameter F and check the generic body. |
| Can a constant hold a failure? | Compare [a named function](boundaries/constant.ava) with [an immediately invoked anonymous function](boundaries/inside.ava). Both can return a failure during compilation. |
| When is a local value available? | In [probe.ava](boundaries/probe.ava), replace `Option.Some(40)` with `Option[i32].None`. Then change `const answer` to `let answer`. The program now returns zero. |
| Which calls remain at runtime? | Inspect `show eval-ir` and `show ir` for [the combined exercise](boundaries/exercise.ava). The constant and the callback both use `compute`. |

### What proves a payload is present?

```sh
./ava show ir examples/outcomes/verification/match.ava
./ava show ir examples/outcomes/verification/operators.ava
./ava show ir examples/outcomes/verification/guard.ava
./ava show asm examples/outcomes/verification/transport.ava
```

* Compare [the matches](verification/match.ava) and [the operators](verification/operators.ava). Count the tests in `recover` and `ignore`, then trace only the blocks reached by `Ok(0)`.
* In [the guarded match](verification/guard.ava), `Ok(0)` and `Err(7)` both reach the second arm. Find the test that permits reading `e`.
* Compare [an explicit return](verification/explicit.ava) with [propagation into a larger result](verification/transport.ava). In [relay.ava](verification/relay.ava) look for the saved `r10` across the call to `read`.
* In [the final exercise](verification/exercise.ava), replace `catch code { return code as i32 }` with `catch _ { (0, 0) }`. The output falls to `35`. Which variant test disappears?

## Which library owns Option?

[digits.ava](libraries/digits.ava) returns a `Result[i32, BadDigit]`. The [client](libraries/main.ava) calls `ok()` before passing an `Option[i32]` to [points.ava](libraries/points.ava). Run the client from source, then give it only the generated interfaces and objects alongside the installed core library.

```sh
src=examples/outcomes/libraries
./ava eval "$src/main.ava"
./ava eval "$src/error.ava"

out=$(mktemp -d)
./ava emit obj "$src/digits.ava" "$out/digits.o" --as-library --module acme.digits
./ava emit obj "$src/points.ava" "$out/points.o" --as-library --module acme.points
cp "$src/main.ava" "$src/error.ava" "$out/"
cat "$out/digits.ava" "$out/points.ava"
./ava check "$out/main.ava"
./ava show ir "$out/main.ava"
./ava show link-names "$out/main.ava"
./ava emit obj "$out/main.ava" "$out/main.o"
./ava link "$out/main.o" "$out/digits.o" "$out/points.o" "$out/app"
./ava build "$out/error.ava" "$out/digits.o" "$out/error"
```

Both interfaces import core. Find `Result[i32, BadDigit].ok` in the client IR and `ava.core.Result` in the link name of `decode`. The client specialises the method. Running `./ava eval "$out/main.ava"` stops at the external call to `decode`.

On x86-64 Linux, check the two exit statuses in the same shell.

```sh
chmod +x "$out/app" "$out/error"
"$out/app" || echo "$?"
"$out/error" || echo "$?"
```

Expect `42` and `217`, the same values printed by the two source runs. Try changing `decode(4, 2)` to `decode(4, 17)` in the copy of main. Rebuild the client with the same objects. It now returns `0` because `ok()` discards the error. [error.ava](libraries/error.ava) uses `catch` to preserve the position and the rejected input.

### Which names belong in the interface?

The [scoring library](libraries/points.ava) can publish a parameter of type `Option[i32]`. On a copy, try `pub fn score(d: Option[i32] = Option.None) -> i32 { d ?? 0 }`. The interface writer still rejects enum defaults. Pass `Option.None` explicitly or publish a wrapper that calls `score(Option.None)`. The commands below use the original library directory from the preceding example.

```sh
./ava show interface "$src/keys.ava" --as-library --module acme.keys
./ava eval "$src/aliases.ava" --no-prelude
./ava show interface "$src/box.ava" --as-library --module acme.box
./ava eval "$src/layout.ava"
```

* [keys.ava](libraries/keys.ava) exports `core0` and re-exports `Option` as `Maybe`. The writer picks `core1` for its own import. [aliases.ava](libraries/aliases.ava) passes a `Maybe` to `keep` and uses its result as an `Option`. It prints `42`.
* [box.ava](libraries/box.ava) uses one import for both `size_of[T]()` and `Option[T]`. [layout.ava](libraries/layout.ava) adds the four bytes of an `i32` to 38. Try generating the interface beside a copy of layout. The client can construct the box without linking a provider object.

## When should we read the second digit?

```sh
./ava eval examples/outcomes/records/matches.ava
./ava eval examples/outcomes/records/record.ava
./ava eval examples/outcomes/records/reader.ava
./ava show ir examples/outcomes/records/reader.ava
```

All three print `42`. [Six matches](records/matches.ava) and [the shorter version](records/record.ava) produce identical IR. Both arguments have already been evaluated when `record` starts. A missing first digit is a clean end. A missing second digit after a valid first digit means `Incomplete`.

| Programme | Result | Experiment |
|---|---:|---|
| [Deferred reader](records/reader.ava) | 42 | The first probe supplies 12. Move `read(1)?` above `checked(a)?` to reach a zero divisor. Compare the two indirect calls in the IR. |
| [Keep the position](records/position.ava) | 42 | The deferred reader reports `Invalid(12)` for both `(12, 4)` and `(4, 12)`. Carrying `BadDigit` preserves the place too. Change `Place.Ones` to `Place.Tens` in the second call to `checked`. The programme now returns 5. |
| [Which error wins?](records/exercise.ava) | 112 | Make the same move to get 7. Keep the new order and replace `Option.Some(12)` with `Option.None` or `Option.Some(0)` to get 0 or 7. |
| [All hundred pairs](records/property.ava) | 42 | Decode the tens and ones of every integer from 0 to 99. Check the position and value of the first invalid digit for `(-1, 10)` and `(9, 10)`. |
| [Check each operation](records/operations.ava) | 42 | Exchange only the two `map_err` arguments here and in [copy.ava](constructors/copy.ava). The sum remains 42 in copy. The first individual check here reports 1. |
