# Compile-time values and dimensions

Run each file separately from the repository root. The test runner also accepts the folder. Only the tests in this folder are selected.

```sh
./ava eval examples/arrays/parameters/repeat.ava
./ava show ir examples/arrays/parameters/repeat.ava
./ava test examples/arrays/parameters
```

## Which calls share an implementation?

| Program | What to look for | Result |
|---|---|---:|
| [repeat](repeat.ava) | `3` and `N = 1 + 2` select the same body for `u8`. The last call selects `i32`. | 42 |
| [rows](rows.ava) | An entire row is the seed. Changing one copy leaves the other intact. | 42 |
| [flag](flag.ava) | A Boolean selects the left or right input. | 42 |
| [small](small.ava) | Addition in a `u8` slot wraps before the call. | 42 |

## What determines a dimension?

| Program | Evidence | Result |
|---|---|---:|
| [result](result.ava) | The declared result supplies both the length and the element type. | 42 |
| [owner](owner.ava) | A field supplies the capacity used in an `impl` method. | 1 |
| [context](context.ava) | A `with` provider supplies two rows of three integers each. | 2 |
| [callback](callback.ava) | A saved function, a generic reference and an anonymous function share the same input shape. | 42 |
| [derived](derived.ava) | The second argument determines `N` before the checker compares `N + 1`. | 42 |
| [product](product.ava) | Match two axes directly and then verify the flat length. | 42 |
| [constants](constants.ava) | [Imported constants](support/dimensions.ava) refer to other constants in their own module. | 24 |

## When does a default apply?

| Program | Experiment | Result |
|---|---|---:|
| [plan](plan.ava) | Override the column count, then the capacity. | 42 |
| [tile](tile.ava) | Infer three columns and obtain six scratch positions. | 6 |
| [shape](shape.ava) | Write the product directly into the type to require exactly six positions. | 0 |
| [delay](delay.ava) | After choosing the length, revisit the callback before choosing its result type. | 42 |
| [guarded](guarded.ava) | Guard a division in the default itself. | 12 |
| [cache](cache.ava) | Compare a supplied step with requests using a calculated step. | 24 |

[Tests](checks.ava) cover the interactions between these rules. To inspect a rejected example, run `./ava check examples/arrays/parameters/errors/step.ava`. Read both locations in the diagnostic.

| Examples that intentionally fail | Reason |
|---|---|
| [runtime](errors/runtime.ava), [width](errors/width.ava), [wrong owner](errors/wrong-owner.ava) | A local value, a different integer width or mismatched implementation parameters. |
| [list](errors/list.ava), [conflict](errors/conflict.ava), [bad length](errors/bad-length.ava), [flat](errors/flat.ava) | A specialised list has the wrong length, two pieces of evidence disagree, a derived length is wrong or a product alone cannot determine the factors. |
| [step](errors/step.ava), [forward](errors/forward.ava), [overflow](errors/overflow.ava) | Even an overridden default must be valid. Only earlier parameters are visible and size arithmetic is checked. |
| [constant](errors/constant.ava), [cycle](errors/cycle.ava), [loop](errors/loop.ava) | An ordinary call requires a later evaluation phase, two constants depend on each other or a layout depends on itself. |
