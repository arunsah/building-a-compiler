# Generic functions

Run these commands from the repository root. Use `--no-prelude` to reproduce the function indices in the lesson.

```sh
./ava run examples/generics/choose.ava --no-prelude
./ava show calls examples/generics/ordered.ava --no-prelude
./ava show ir examples/generics/ordered.ava --no-prelude
```

[choose.ava](choose.ava) prints 42. It selects `false`, then 40 and 2. The two integer calls share a body even though their arguments differ.

## What identifies a specialisation?

In [ordered.ava](ordered.ava), read the type arguments in the order `[T, U]` from the declaration of `second`.

| Call | T | U | Function index | Result |
| --- | --- | --- | --- | --- |
| `second[bool, i32](false, 19)` | `bool` | `i32` | 2 | 19 |
| `second[U = i32, T = bool](true, 23)` | `bool` | `i32` | 2 | 23 |
| `second[i32, bool](1, true)` | `i32` | `bool` | 3 | `true` |

The first two rows refer to the same declaration with the same ordered types. Check the runtime IR for three calls and two definitions of `second`.

[Import the same declaration under two names](imports/main.ava). Save `pick[i32]` in `f` and call `choose[T = i32]` directly. Look for one indirect call, one direct call and a single definition of `choose[i32]`.

## What can take the place of T?

- [spans.ava](spans.ava) chooses a `Span`, a predicate and an integer. The spans `[22, 40)` and `[34, 52)` have the same length. Change `true` to `false` in the choice between `same_length` and `same_span`. The result changes from 42 to 0.
- [values.ava](values.ava) selects `(16, 5)` and `twice`. The callback receives 21.
- [with.ava](with.ava) gets 40 from a lexical provider and 2 from an explicit contextual argument. Both calls use `select[i32]`.

In [unused.ava](unused.ava), nobody calls `apply[T, U]`. Try replacing `op(x)` with `x`. The checker still has to justify the result for every allowed pair of types. It reports `expected 'U' as the function result, found 'T'`. Compare that with passing `false` in place of `1` to `choose[i32]` in [choose.ava](choose.ava). This time the mistake is in the caller.

## How often does a recursive function run?

```sh
./ava run examples/generics/phases.ava --no-prelude
./ava show eval-ir examples/generics/phases.ava --no-prelude
./ava show ir examples/generics/phases.ava --no-prelude
```

[phases.ava](phases.ava) prints 5. Follow `n` down to zero, counting the last invocation too.

| Binding | First call | Values of `n` | Result |
| --- | --- | --- | --- |
| `const a` | `rotate[i32, bool]` | 3, 2, 1, 0 | 3 |
| `let b` | `rotate[bool, i32]` | 2, 1, 0 | 2 |

Compare `main` in the two listings. The first call becomes `const.i32 3`. Why do both specialisations survive? The call for `b` swaps the type arguments on its first recursive step and needs `rotate[i32, bool]` again. Change `let b` to `const b` and check that both definitions disappear from runtime IR.

Try the same experiment with `flag` in [repeat.ava](repeat.ava). Only `repeat[bool]` disappears. The two integer calls still need `repeat[i32]`.

| Program | Follow the recursive calls | Result |
| --- | --- | --- |
| [rotate.ava](rotate.ava) | Swapping the types twice returns to the first specialisation. | 3 |
| [mutual.ava](mutual.ava) | `even[i32]` and `odd[i32]` call each other. | 42 |
| [fixed.ava](fixed.ava) | The type changes once from `i32` to `(i32,)` and stays there. | 0 |

## Which argument determines the type?

Start with [widths.ava](inference/widths.ava). Both callbacks add 10 to 250. The first input fixes the width to a byte, so the sum wraps to 4. The second result is annotated `u16`, giving 260. The interpreter prints 264.

```sh
./ava show calls examples/generics/inference/widths.ava --no-prelude
./ava show ir examples/generics/inference/order.ava --no-prelude
./ava run examples/generics/inference/context.ava --no-prelude
```

| Program | What to follow | Result |
| --- | --- | ---: |
| [compose](inference/compose.ava) | The second callback converts a byte to the first callback's input type. | 42 |
| [swap](inference/swap.ava) | The expected tuple fixes the input widths in reverse order. | 264 |
| [order](inference/order.ava) | The checker can learn the type from `ones` first. Execution still increments `x` in `tens` before reading it for `ones`. | 42 |
| [partial](inference/partial.ava) | Compare positional, named and mixed type arguments. All three calls select function 2. | 42 |
| [results](inference/results.ava) | The outputs are `bool`, `u8` and `u16`. Only the middle call needs the default. | 301 |
| [context](inference/context.ava) | The provider supplies 300. The two overrides give 4 and 260. Remove the annotation on `c` to get 308 in total. | 564 |

## When does a function value acquire its type?

In [transform](references/transform.ava), each occurrence of `identity` can select a different type. Its input and result share one type parameter. In [saved](references/saved.ava), `let f = identity` fixes `f` to `fn(u8) -> u8`. The program prints 264. Replacing the second call's `identity` with `f` produces a type error.

- [Specify just the output](references/partial.ava). The annotation on `convert` supplies the missing input type.
- [Save a function under one provider](references/providers.ava). Observe that the calls receive 19 and 23, even though 5 was in scope when the function was saved.
- [Return an anonymous function](references/relay.ava). Follow the enclosing type through `make`, `relay` and `transform`.
- [Compare two identical references](references/share.ava). Run `./ava show ir examples/generics/references/share.ava --no-prelude`. Change both `let` bindings to `const` and repeat. Only `main` remains, including the addition.

Each of these four programs prints 42. Use `ava run` for full results. Linux exit statuses retain only the low byte.

## How does a bound affect a method call?

Compare [two calls with the same spelling](traits/scale.ava) and [two traits that define the same method](traits/bounds.ava). The [trait examples](traits/README.md) trace each call through specialisation and show how to resolve an ambiguous method.
