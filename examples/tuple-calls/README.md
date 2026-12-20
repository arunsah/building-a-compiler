# Passing and returning composite values

Run these commands from the repository root after building the compiler. At the end of Section 4, we can inspect tuple calls through `show eval-ir`. The interpreter will learn to transfer the components in Section 5. For now, `check`, `run` and native output stop at this boundary for programmes with tuple parameters or results.

## When do we read the pair?

These four examples run now. Each keeps the tuple inside one function.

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
```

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
