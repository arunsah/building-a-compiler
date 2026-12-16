# Ordinary and contextual arguments

Build with `cc ava.c -o ava` in the repository root. Run each client with `./ava run examples/contexts/main.ava`, substituting the path below.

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
