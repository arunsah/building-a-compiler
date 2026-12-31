# Which method does Ava call?

Run these commands from the repository root.

```sh
./ava eval examples/generics/traits/scale.ava --no-prelude
./ava show calls examples/generics/traits/scale.ava --no-prelude
./ava show ir examples/generics/traits/scale.ava --no-prelude
```

In [scale.ava](scale.ava), `x.scale(2)` appears twice. In `main` the checker knows `x` is a `Value`, so it selects the inherent method. In `twice` it knows only that `T` implements `Scale`. The two methods have the same signature. One adds and the other multiplies.

| Expression | Target with the prelude disabled | Result |
| --- | --- | ---: |
| `x.scale(2)` in `main` | Function 0, the inherent method | 23 |
| `twice(x)` | Function 4, which calls function 1 | 42 |
| `Scale[Self = Value].scale(x, 2)` | Function 1, the trait implementation | 42 |

The program checks all three results and returns `a + b`, or 65. Look for `@f1.Value.scale` inside `twice[Value]`. Resolving the method again after substituting `Value` would accidentally select addition.

## What if two traits offer the same method?

```sh
./ava eval examples/generics/traits/bounds.ava --no-prelude
```

[Shift](ops/add.ava) adds and [Scale](ops/multiply.ava) multiplies. In [bounds.ava](bounds.ava), `left` uses `T: Shift` and `right` uses `where T: Scale`. The three terms are 12, 20 and 10. Try replacing `right(10)` with `10.scale(2)`. The checker points to both candidates. Use `Shift.scale(10, 2)` to choose addition and get 34.

## What if one function needs both operations?

In [combined.ava](combined.ava), `T: Scale + Shift` requires both implementations. The two calls inside `both` name their traits explicitly.

```sh
./ava eval examples/generics/traits/combined.ava --no-prelude
./ava show calls examples/generics/traits/combined.ava --no-prelude
```

For 21, `Scale.scale` gives 42 and `Shift.scale` gives 23. The sum is 65. Try replacing the sum with `x.scale(2)`. Both methods still apply. Swapping the order of the bounds cannot resolve the ambiguity.

## More examples

Each program in this table returns 42 except [field.ava](field.ava), which returns 65.

| Program | What to follow |
| --- | --- |
| [Field or method](field.ava) | The field holds a function. The bound still chooses the trait method inside `twice`. |
| [Defaults and a saved function](apply.ava) | `var self` changes a copy. A saved function needs an explicit `x`. |
| [Two modules](ownership/main.ava) | The defaults use `FACTOR` and `BIAS` from the [trait declaration](ownership/ops.ava). |
| [Context forwarding](forward.ava) | `plain` uses the default bias of 1. `forward` passes 6. |
| [Scoring spans](score.ava) | Inferred and named type arguments select the same implementation. |
| [Associated function](initial.ava) | The bound permits `T.zero()` without a receiver. |
| [Anonymous default](mapper.ava) | Substitute `Self` for each integer width before checking the callback. |
| [Nested types](nested.ava) | Follow `Self` through a callback, a tuple and a contextual parameter. |
| [Passing a bound along](relay.ava) | Remove `: Scale` from `U` to see why `relay` needs its own bound. |

Compare [an alias](lookup/short.ava), [an open import](lookup/open.ava), [a namespace](lookup/namespace.ava) and [an imported helper](lookup/helper.ava). The [qualified calls](lookup/qualified.ava) select each trait explicitly and return 65.
