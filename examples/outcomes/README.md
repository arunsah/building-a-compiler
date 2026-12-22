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
