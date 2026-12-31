# Generic functions

Run these commands from the repository root. Use `--no-prelude` to reproduce the function indices in the lesson.

```sh
./ava eval examples/generics/choose.ava --no-prelude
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
./ava eval examples/generics/phases.ava --no-prelude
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
./ava eval examples/generics/inference/context.ava --no-prelude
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

Each of these four programs prints 42. Use `ava eval` for full results. Linux exit statuses retain only the low byte.

In [order.ava](references/order.ava), can we select `identity` before we know what value the second argument will produce?

```sh
./ava show calls examples/generics/references/order.ava --no-prelude
./ava show ir examples/generics/references/order.ava --no-prelude
./ava eval examples/generics/references/order.ava --no-prelude
```

The block ends in `x`, so its type is `u16`. That is enough to select `identity[u16]`. In the IR, find the function address before the increment. The increment executes once, both calls return 21 and the sum is 42.

## How does a bound affect a method call?

Compare [two calls with the same spelling](traits/scale.ava) and [two traits that define the same method](traits/bounds.ava). Then [require both traits on one type](traits/combined.ava). The [trait examples](traits/README.md) trace each call through specialisation and show how to resolve an ambiguous method.

## Which equality does the operator use?

Build the compiler beside `lib/` and leave automatic core lookup enabled for the following examples unless a command disables it.

```sh
./ava eval examples/generics/equality/span.ava
./ava show calls examples/generics/equality/span.ava
./ava eval examples/generics/equality/aliases/main.ava --no-prelude
```

In [span.ava](equality/span.ava), both spans have length 18. The inherent method `a.equal(b)` returns true. Follow `==` and `!=` in the call listing. Both select the implementation of `Equal`, which compares the endpoints. The generic `same` uses that rule for spans and integer equality for their lengths. Both programs above return 42.

| Try | What to look for |
| --- | --- |
| [key](equality/key.ava) and [score](equality/score.ava) | The key ignores `seen`. The first program returns 42. The second scores 2, then 4 if you change the second id to 8. |
| [ordered](equality/ordered.ava) | Each operand runs once, left to right. Negating the comparison leaves `n` at 2. |
| [bounded](equality/bounded.ava) and [callable](equality/callable.ava) | Compare unit, integers, Booleans and tuples. Save `Eq.equal` as a function with an integer signature. |
| [aliases](equality/aliases/ranges.ava) and [standalone](equality/standalone.ava) | Try `--no-prelude`. The first module explicitly imports `Equal` as `Eq`. The second uses only built-in comparisons. |

## What does @derive(Equal) generate?

Compare the [handwritten implementation](equality/span.ava) with [the derived one](derive/span.ava). Both return 42. The compiler generates one trait method that compares fields in declaration order. In [nested.ava](derive/nested.ava), the generated method calls the handwritten comparison for `Key`. Two entries can be equal even when their keys were last used at different times.

```sh
./ava eval examples/generics/derive/score.ava
./ava show ir examples/generics/derive/paths.ava --no-prelude
```

[Score the three comparisons](derive/score.ava). The program returns 6. Set `b.active` to `true` and it returns 3. In [paths.ava](derive/paths.ava), find the same generated method behind a saved function and a generic call.

- [Skip a division by zero](derive/skip.ava). Both operands run, but the first unequal field ends the comparison. Give both rows the same id to reach the division.
- [Compare empty markers](derive/empty.ava) and [a tuple containing a marker](derive/fields.ava). Count the effects of evaluating the operands even when a field occupies no space.
- [Compare private stamps](derive/private/main.ava). The [defining module](derive/private/item.ava) can read both stamps.
- [Compare tasks by id](derive/callback.ava). The outer structure can derive equality because `Task` supplies its own rule for comparing jobs that carry callbacks.

## How much space does a packet need?

```sh
./ava show layout examples/generics/layout/packet.ava
./ava show ir examples/generics/layout/packet.ava
./ava eval examples/generics/layout/packet.ava
```

In [packet.ava](layout/packet.ava), `header` starts at byte 4 and `count` starts four bytes into the header. The path `.header.count` therefore gives 8. The target lays out the packet in 16 bytes with alignment 4. The program returns `16 + 8 + 4 = 28`. Move `active` just after `tag` so it fits in the padding. The header stays put and the result falls to 24.

The `const` call to `stride[Packet]` disappears from runtime IR. In [stride.ava](layout/stride.ava), both ordinary calls remain. Look inside their bodies for the constants 1 and 4. The program returns 14.

| Try | Question | Result |
| --- | --- | ---: |
| [token](layout/token.ava) | How does the offset change when the token sits inside an entry? | 42 |
| [values](layout/values.ava) | What alignment does an empty value need? How large is a function value? | 42 |
| [alias](layout/alias.ava) | Does a local `end` affect the path `.end`? | 42 |
| [ordinary](layout/ordinary.ava) | Which `size_of` is the [core query](../../lib/core/layout.ava)? | 42 |
| [visible](layout/access/visible.ava) | Can you traverse the [private header](layout/access/types.ava) to read a public field offset? Try `.header.count`. | 12 before the edit |

## What must a library client receive?

[The client](distribution/source/main.ava) imports `score` from a file. A [second route](distribution/source/api.ava) re-exports the function as `points_for` and its trait as `Rated` through a folder. Try these commands from the repository root.

```sh
src=examples/generics/distribution/source
./ava show names "$src/main.ava" --no-prelude
./ava show calls "$src/main.ava" --no-prelude
./ava eval "$src/main.ava" --no-prelude
```

Both calls select function 5, `score[Ticket]`. The client's `Ticket.points` supplies 18 and 22. The [private helper](distribution/source/ops/score.ava) adds one to each value, giving 42. The client's own `adjust` would have given 240.

Now run [client.ava](distribution/library/client.ava) beside the [source implementation](distribution/library/wrapper.ava). Copy the same file beside the generated interface in a fresh directory and compile it once.

```sh
src=examples/generics/distribution/library
out=$(mktemp -d)
./ava eval "$src/client.ava" --no-prelude
cp "$src/client.ava" "$out/"
for name in wrapper imported extended; do
    ./ava emit obj "$src/$name.ava" "$out/$name.o" --as-library --module acme.wrapper --no-prelude
done
cmp "$out/wrapper.ava" "$out/imported.ava"
cat "$out/extended.ava"
./ava emit obj "$out/client.ava" "$out/client.o" --no-prelude
for name in wrapper imported extended; do
    ./ava link "$out/client.o" "$out/$name.o" "$out/app-$name"
done
```

[imported.ava](distribution/library/imported.ava) takes `identity` from [helpers.ava](distribution/library/helpers.ava). The ordinary import keeps it out of the public interface, so `cmp` prints nothing. [extended.ava](distribution/library/extended.ava) adds `keep_flag`. It needs `identity[bool]` as well as `identity[i32]`. The interface still names only the concrete functions. On x86-64 Linux, each executable exits with status 42.

```sh
for app in "$out"/app-*; do
    chmod +x "$app"
    status=0
    "$app" || status=$?
    echo "$app returned $status"
done
```

Try `./ava run "$out/client.ava" --no-prelude`. The interpreter reaches an external call and reports that it requires native execution. Run [constant.ava](distribution/library/constant.ava) beside the original source to get 42. Copy it into `"$out"` and check it again. The same missing body now matters during compilation.

## When does the last scoring body disappear?

[Two spans](scores.ava) have different endpoints but equal lengths. Leave automatic lookup enabled so `@derive(Equal)` can find the core trait.

```sh
./ava eval examples/generics/scores.ava
./ava show calls examples/generics/scores.ava
./ava show eval-ir examples/generics/scores.ava
./ava show ir examples/generics/scores.ava
```

The result is 42. The direct comparison uses `same[Span]`. The function type of `same_length` selects `same[u32]`, which the program calls indirectly. Both scores use `score[Span]`. Try one edit at a time in a copy.

| Change | Result | What happened? |
| --- | ---: | --- |
| Give `b` the same endpoints as `a` | 1 | The first comparison returned true. |
| Set only `b.end` to 53 | 2 | The saved function compared 18 and 19. |
| Change only the lexical bonus to 7 | 3 | The second score became 43. |
| Make only `x` a `const` | 42 | One call to `score[Span]` remains in runtime IR. |
| Make both `x` and `y` constants | 42 | Both calls remain in evaluation IR. The scoring body disappears from runtime IR. |
