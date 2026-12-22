# Option and Result · Lesson 30

Run from the repository root. Start with the same two digits in three decoders.

```sh
./ava run examples/outcomes/local.ava --no-prelude
./ava run examples/outcomes/match.ava
./ava run examples/outcomes/decoder.ava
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
./ava run examples/outcomes/shadow.ava --no-prelude
```

Compare `ops.option` with the entry for `Maybe` in each listing. [client.ava](client.ava) uses the automatic core import. [shadow.ava](shadow.ava) imports core explicitly and also declares its own `Option`. Change the type of `answer` to the local `Option[i32]` to see why matching names and fields are insufficient.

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
