# Ordinary and contextual arguments

Build with `cc ava.c -o ava` in the repository root. Run each client with `./ava eval examples/contexts/main.ava`, substituting the path below.

From Lesson 14 onward, write `scale: i32` to declare a parameter and `scale = 8` to supply a named argument in either list. Earlier lesson tags use `scale: 8` at call sites.

## Passing settings explicitly

| Client | Result | What to compare |
|---|---:|---|
| [main](main.ava) | 42 | The default of middle reaches leaf as an explicit argument. |
| [leaf-default](leaf-default.ava) | 35 | Omitting bias in middle makes leaf use zero on every call. |
| [pair](pair.ava) | 42 | Both calls receive the same settings. |
| [pair-mixed](pair-mixed.ava) | 41 | Only the second call uses the default of leaf. |
| [total](total.ava) | 64 | Two calls to pair supply the same settings to four calls to leaf. |
| [contextual/explicit](contextual/explicit.ava) | 42 | Supply named contextual arguments across a file boundary. |
| [contextual/transform](contextual/transform.ava) | 42 | Omit one ordinary argument and one contextual argument. |
| [reordered](reordered.ava) | 42 | Name all five ordinary arguments. |
| [contextual/reordered](contextual/reordered.ava) | 42 | Split the same values between two lists. |
| [contextual/order](contextual/order.ava) | 213 | Observe the evaluation order by incrementing a counter. |

## Forwarding and defaults

| Client | Result | What to compare |
|---|---:|---|
| [contextual/forward](contextual/forward.ava) | 42 | Middle forwards scale to leaf. Leaf supplies its own default bias. |
| [contextual/defaults](contextual/defaults.ava) | 44 | Middle forwards its default bias of 2 to leaf. |
| [contextual/imported-default](contextual/imported-default.ava) | 44 | The default uses the private helper in [adjustment.ava](contextual/adjustment.ava). |

Run `./ava show typed examples/contexts/contextual/defaults.ava` to see which bindings supply the call to leaf. Compare `show eval-ir` with `show ir` to see how the compiler replaces the request for the default of middle with a constant.

## Which order matters?

Compare the two signatures and then the runtime instructions. The signatures differ. Both calls use the same five physical slots.

```sh
./ava show signatures examples/contexts/reordered.ava
./ava show signatures examples/contexts/contextual/reordered.ava
./ava show ir examples/contexts/reordered.ava
./ava show ir examples/contexts/contextual/reordered.ava
```

In the counter example, the first expression supplies the second parameter. The next supplies the first parameter. The contextual expression is evaluated last. The digits in 213 reveal the value received by each parameter.

## Lexical providers

A declaration in a `with` block creates a local binding that can also supply an omitted contextual argument. Run `./ava show typed examples/contexts/contextual/shadow.ava` to see how the same spelling can refer to two different bindings in one call.

| Client | Result | What to compare |
|---|---:|---|
| [providers](contextual/providers.ava) | 50 | Each initialiser can read the preceding declarations. |
| [total](contextual/total.ava) | 64 | Compare [the explicit version](total.ava) with forwarding through two functions. |
| [nested](contextual/nested.ava) | 65 | The outer scale becomes visible again after each inner block. |
| [shadow](contextual/shadow.ava) | 21 | The ordinary argument reads 3 and the forwarded scale supplies 7. |
| [mutable](contextual/mutable.ava) | 42 | An ordinary argument updates scale before the forwarded read. |
| [order-bias](contextual/order-bias.ava) | 43 | A written contextual argument also runs before forwarding. |
| [copy](contextual/copy.ava) | 78 | A mutable parameter changes only its own integer copy. |
| [loop](contextual/loop.ava) | 15 | Three entries initialise the provider for six calls. |
| [early](contextual/early.ava) | 17 | An early return skips forwarding and the call. |

## Compile-time evaluation

Use `./ava show ir examples/contexts/contextual/const-provider.ava` and repeat with `const-call.ava`. Both programs return 45. Which call survives in the first program?

| Client | Result | What to compare |
|---|---:|---|
| [const-provider](contextual/const-provider.ava) | 45 | The compiler evaluates square and passes 9 to calculate at runtime. |
| [const-call](contextual/const-call.ava) | 45 | The compiler evaluates both calls. |
| [const-storage](contextual/const-storage.ava) | 42 | A nested calculation reads storage created during compile-time evaluation. |
| [skipped-provider](contextual/skipped-provider.ava) | 42 | Change false to true to see why the runtime provider is unavailable. |

## Scope, stack arguments and the final comparison

| Client | Result | What to compare |
|---|---:|---|
| [consecutive](contextual/consecutive.ava) | 32 | The semicolons discard two block results. The last call uses its default. |
| [seventh](contextual/seventh.ava) | 42 | Six integer inputs fill the argument registers. The seventh arrives on the stack. |
| [recursive-scale](contextual/recursive-scale.ava) | 60 | The recursive calls forward 3 and then 4. |
| [shared](shared.ava) | 42 | Ordinary calls reuse the same immutable values as the final program. |
| [final](contextual/final/main.ava) | 42 | Compare the results 11, 19 and 12 with the opening example. Keep [math.ava](contextual/final/math.ava) beside this main file. |
