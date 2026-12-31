# Structures and methods

Run these commands from the repository root after building the compiler.

```sh
./ava eval examples/structures/meaning.ava --no-prelude
./ava check examples/structures/span.ava --no-prelude
./ava eval examples/structures/span.ava --no-prelude
```

[meaning.ava](meaning.ava) prints 42. Look at the argument of `byte_count`. Why did the compiler let us count the bytes in a time interval?

In [span.ava](span.ava), change `byte_count(source_span)` to `byte_count(time_interval)` and check it again. Both fields still have type `u32`. The checker can now tell us that the argument has type `Interval` where the function expects `Span`.

Both original programs print 42. A successful `check` includes required evaluation of declared defaults, even for a structure the program never constructs.

## Which value goes where?

```sh
./ava show typed examples/structures/fields.ava --no-prelude
./ava show eval-ir examples/structures/order.ava --no-prelude
./ava eval examples/structures/order.ava --no-prelude
```

In [fields.ava](fields.ava), find `field end [field 1]`. Its child reads `name end [binding 0]`. The first supplied expression reads the first local and supplies the second field.

In [order.ava](order.ava), `end` increments `start` before the shorthand reads it. Find the store and the later load. The difference between 50 and 5 is 45. Move `start,` above `end = ...` and inspect the IR again. The shorthand now reads 4, giving 46.

## How large is a token?

```sh
./ava show layout examples/structures/layout.ava --no-prelude
./ava eval examples/structures/layout.ava --no-prelude
```

In [layout.ava](layout.ava), `Token` occupies 16 bytes and `Reordered` occupies 12. Both contain the same field types. Find `entry.token.span.end` by adding 4, 4 and 4. The endpoint begins at byte 12 of the first entry and byte 36 of the second because each `Entry` occupies 24 bytes.

## Which differences reach the machine?

From the repository root, compare [width.ava](width.ava) and [ir/span.ava](ir/span.ava). Both evaluate the end before the start. Compare the types of the parameters, then compare the generated files.

```sh
out=$(mktemp -d)
./ava show eval-ir examples/structures/width.ava --no-prelude
./ava show eval-ir examples/structures/ir/span.ava --no-prelude
./ava emit obj examples/structures/width.ava "$out/tuple.o" --no-prelude
./ava emit obj examples/structures/ir/span.ava "$out/span.o" --no-prelude
cmp "$out/tuple.o" "$out/span.o"
./ava build examples/structures/width.ava "$out/tuple" --no-prelude
./ava build examples/structures/ir/span.ava "$out/span" --no-prelude
cmp "$out/tuple" "$out/span"
```

Both comparisons succeed silently. Comparing the object files first checks information the linker might discard. To execute the generated file on Linux x86-64, run `chmod +x "$out/span"` and then `"$out/span"`. Inspect `echo $?` immediately afterwards for exit status 42. On either host, `./ava eval examples/structures/ir/span.ava --no-prelude` prints 42.

Try `show eval-ir` on these variations.

| Example | What to look for | Result |
| --- | --- | ---: |
| [mixed.ava](ir/mixed.ava) | Two projections use position 1 with different parent types. | 52 |
| [empty.ava](ir/empty.ava) | The marker has a value number. The unit field keeps the call to `validate`. | 42 |
| [early.ava](ir/early.ava) | The end survives but the constructor disappears. | 7 |
| [branch.ava](ir/branch.ava) | Change `false` to `true` to leave before construction. | 42 |
| [entry.ava](ir/entry.ava) | Follow the order of the calls and the two constructors. | 52 |

## What crosses a call?

```sh
./ava eval examples/structures/calls/two.ava --no-prelude
./ava show eval-ir examples/structures/calls/job.ava --no-prelude
./ava show ir examples/structures/calls/job.ava --no-prelude
./ava show asm examples/structures/calls/token.ava --no-prelude
```

Each example in `calls/` prints 42. In the two listings for `job.ava`, count calls to `execute` in `main`. Only the second call survives required evaluation.

| Example | Try this |
| --- | --- |
| [span.ava](calls/span.ava) and [two.ava](calls/two.ava) | Follow the two words through `keep`. Why could a mistaken copy pass the single-call example and give 52 for two calls? |
| [small.ava](calls/small.ava) | Count the words for an empty marker and a receipt. Check the increment in the unit field. |
| [token.ava](calls/token.ava) and [select.ava](calls/select.ava) | Find the input address in `rdi`. Which function also needs a result address in `r10`? |
| [boundary.ava](calls/boundary.ava) | After five scalar arguments, compare the locations of the last argument for a span and a token. |
| [routes.ava](calls/routes.ava) | Pass a span directly, indirectly and through `with`. Compare with the required calculation. |
| [join.ava](calls/join.ava) | Inspect the block parameter of `choose`. Replacing a whole span preserves an earlier copy. |
| [job.ava](calls/job.ava) | Find the function reference, nested span and tuple when the compiler reconstructs the saved job. |

## Which endpoint receives the sum?

```sh
./ava eval examples/structures/updates/copy.ava --no-prelude
./ava eval examples/structures/updates/nested.ava --no-prelude
./ava show ir examples/structures/updates/nested.ava --no-prelude
./ava eval examples/structures/updates/siblings.ava --no-prelude
```

[Copy a span](updates/copy.ava) before changing its endpoint. The saved endpoint stays 20. In [nested.ava](updates/nested.ava), find the `load.i32 local.0.span.end` before the second `store.Row`. One branch returns 100 immediately. The other adds 22 to the saved 20 and writes 42 into the **current** row, preserving the new start and tag.

The first two runs print 42. [siblings.ava](updates/siblings.ava) prints 433. Change only `row.span.end +=` to `row.span.end =` and try again. Why does the result drop to 413?

| Example | What to look for |
| --- | --- |
| [whole.ava](updates/whole.ava) | Copy both endpoints with one `store.Span`. Changing the new start leaves the saved span intact. |
| [receipt.ava](updates/receipt.ava) and [empty.ava](updates/empty.ava) | Compare an assignment to `()` with an assignment to an empty structure. Both increment a counter. Only the latter needs a typed field store. |
| [computed.ava](updates/computed.ava) | Both blocks run, even though the first selects a unit field. |
| [job.ava](updates/job.ava) | Change `copy.input.0.end` and replace a callback while preserving the original job. |

## When is a field default evaluated?

```sh
./ava eval examples/structures/defaults.ava --no-prelude
./ava show typed examples/structures/defaults/price/main.ava --no-prelude
./ava show eval-ir examples/structures/defaults/price/main.ava --no-prelude
./ava show ir examples/structures/defaults/price/main.ava --no-prelude
./ava eval examples/structures/defaults/price/main.ava --no-prelude
```

Start with [the origin and two points](defaults.ava). In [the order example](defaults/price/main.ava), `STANDARD` is 99 in the caller and 6 in [prices.ava](defaults/price/prices.ava). Find `default = 6` in the checked tree. Compare `field_default.i32 @s0.Price.delivery` with `const.i32 6` in the two IR listings. The explicit zero for pickup stays zero. Both programs print 42.

| Example | Try this | Result |
| --- | --- | ---: |
| [order.ava](defaults/order.ava) | Follow the written order of the two expressions, then inspect the declaration order of the constructor operands. | 42 |
| [checked.ava](defaults/checked.ava) | Count the `field_default.void` requests. One caller supplies `()` explicitly. | 42 |
| [early.ava](defaults/early.ava) | Find the return that skips the division. Change the default fee to `1 / 0` and run `check`. | 42 |
| [scopes.ava](defaults/scopes.ava) | Each default declares its own `n`. The addition in `u8` wraps to 4. | 42 |
| [reuse.ava](defaults/reuse.ava) | Count four uses of 6 in runtime IR. Is there still a multiplication? | 24 |
| [job.ava](defaults/job.ava) | Check the inferred callback type with `show typed`. Mutate one input and read the other. | 42 |
| [finite.ava](defaults/finite.ava) | Replace `A { x = 6 }.x` with `A {}.x` to make the default depend on itself. | 6 |
| [standard.ava](defaults/standard.ava) | Compare the two IR listings. Remove `delivery = 6` inside `standard` to introduce a cycle through a function. | 42 |
| [mixed.ava](defaults/mixed.ava) | Follow a module constant to a field default and then to a contextual parameter default. | 42 |

## What else can we check?

| Example | Try this |
| --- | --- |
| [flags.ava](flags.ava) | Compare the parentheses around the literal in the `if` condition with the argument list in the `while` condition. |
| [queue.ava](queue.ava) | Follow the forward reference from `Queue` to `Job`. Replace the field `run: fn(Queue) -> i32` with `owner: Queue` to see why the compiler rejects a cycle through stored values. |
| [job.ava](job.ava) | Find the type of `x` in `show typed`. Change 7 to 256 and check which field supplies the expected type. |

## Can a client construct every type it can name?

```sh
./ava check examples/structures/visibility/main.ava --no-prelude
./ava show typed examples/structures/visibility/main.ava --no-prelude
```

[The client](visibility/main.ava) constructs a `ByteRange` and stores it in a `ranges.Span`. The [folder import](visibility/api/exports.ava) gives the same declaration another name.

Now replace `ranges.cursor(span)` with `ranges.Cursor {}`. Both fields have defaults in [ranges.ava](visibility/ranges.ava), but only the defining module may initialise the private field. Restore the call and try reading `c.span.start` in place of `c.position`. Which step in the path fails?

## What does the dot supply?

Use the compiler built beside `lib/` in the repository root. In a [factory](methods/associated/spans.ava), `Self` names the structure. In a [method](methods/receiver/spans.ava), `self` receives a value. Compare these two ways of supplying it.

```sh
methods=examples/structures/methods
./ava eval "$methods/associated/main.ava"
./ava eval "$methods/receiver/chain.ava"
./ava show ir "$methods/receiver/chain.ava"
./ava show ir "$methods/receiver/qualified.ava"
```

Both runs print 42. The two listings agree. The call to `advanced` receives the span first, then the default distance of one. Now try the following variations with `./ava eval`.

| Example | What to follow | Result |
| --- | --- | ---: |
| [A factory as a value](methods/associated/aliases.ava) | Two names for one type and an indirect call to its factory | 42 |
| [Two empty literals](methods/associated/question.ava) | `Self {}` uses the field defaults. `Self.EMPTY` supplies both endpoints explicitly. | 10 |
| [Receiver first](methods/receiver/order.ava) | Save the span before the argument replaces it with `Span.EMPTY`. | 42 |
| [Stored method](methods/receiver/stored.ava) | `Span.len` still expects a receiver when called through `measure`. | 42 |
| [Function field](methods/receiver/callback.ava) | `job.run(21)` passes just one integer. | 42 |
| [Context and defaults](methods/receiver/context.ava) | Forward `bias`, then supply it explicitly. | 42 |
| [Required evaluation](methods/receiver/required.ava) | Look for the disappearance of all three calls in `show ir`. | 42 |

## Which library gives an integer a method?

Open [integers.ava](../../lib/core/integers.ava). The selected core library supplies `i32.MAX` and `i32.max`. Keep automatic lookup enabled for the next commands.

```sh
numbers=examples/structures/methods/primitive
./ava eval "$numbers/main.ava"
./ava eval "$numbers/receivers.ava"
./ava eval "$numbers/receiver-expressions.ava"
./ava eval "$numbers/alias-receiver.ava"
./ava eval "$numbers/stored.ava"
./ava eval "$numbers/application.ava" --lib-root "$numbers/add"
./ava eval "$numbers/application.ava" --lib-root "$numbers/mul"
```

The first five runs print 42. Try a literal, a parameter and a mutable variable in [receivers.ava](methods/primitive/receivers.ava). In [alias-receiver.ava](methods/primitive/alias-receiver.ava), why does `i32.max(ten, 32)` give 42 while `ten.max(32)` gives 32? Follow the import to [numbers.ava](methods/primitive/numbers.ava).

The last two commands use the same [application](methods/primitive/application.ava). One core [adds](methods/primitive/add/core/math.ava), the other [multiplies](methods/primitive/mul/core/math.ava). Expect 23 and 42. These two teaching libraries supply `adjust` only when selected.

## What crosses a library boundary?

Start with [the source client](libraries/ranges/main.ava) and [the library](libraries/ranges/ranges.ava). Then copy the client next to the generated interface in a fresh directory. The import string stays the same.

```sh
src=examples/structures/libraries/ranges
out=$(mktemp -d)
./ava eval "$src/main.ava"
./ava eval "$src/required.ava"
./ava emit obj "$src/ranges.ava" "$out/ranges.o" --as-library --module acme.ranges
cp "$src/main.ava" "$out/main.ava"
./ava check "$out/main.ava"
./ava show ir "$out/main.ava"
./ava emit obj "$out/main.ava" "$out/main.o"
./ava link "$out/main.o" "$out/ranges.o" "$out/app"
```

Both source runs print 42. Open `"$out/ranges.ava"` and compare the value of `Span.EMPTY` with the declaration of `between`. In the client IR, count one call to `between`, one to `advanced` and three to `len`. To run the linked program on Linux x86-64, use `chmod +x "$out/app"`, then `"$out/app"` and immediately `echo $?`. Expect 42.

Try `./ava eval "$out/main.ava"` separately. The interpreter stops at the external call to `between`. If you copy [required.ava](libraries/ranges/required.ava) beside the generated interface, even `check` needs that body. Compare with the [private bounds example](libraries/privacy/main.ava) where `Window {}` can use a published constant at compile time.

[Check a prefix](libraries/ranges/prefix.ava) by its length and beginning. [Compare two slices of the span](libraries/ranges/question.ava) and try [empty and oversized requests](libraries/ranges/limits.ava). These source programs return 30, 2 and 42 respectively.

## Does renaming a type change its owner?

```sh
src=examples/structures/libraries/publication
out=$(mktemp -d)
./ava emit obj "$src/math.ava" "$out/math.o" --as-library --module acme.math
cp "$src/view.ava" "$out/facade.ava"
./ava show interface "$out/facade.ava" --as-library --module acme.view > "$out/view.ava"
cp "$src/main.ava" "$out/main.ava"
./ava build "$out/main.ava" "$out/math.o" "$out/app"
```

The [forwarding file](libraries/publication/view.ava) calls the type `Window`. The [client](libraries/publication/main.ava) calls it `Range`. Find `struct Span as Window` in the generated view. The implementation still comes from `acme.math`. The linked program returns 42.

## Which changes require a new client?

```sh
src=examples/structures/libraries/contracts
out=$(mktemp -d)
./ava emit obj "$src/math.ava" "$out/math.o" --as-library --module acme.math
cp "$src/main.ava" "$out/main.ava"
./ava emit obj "$out/main.ava" "$out/main.o"
./ava link "$out/main.o" "$out/math.o" "$out/original"
./ava emit obj "$src/defaults.ava" "$out/defaults.o" --as-library --module acme.math
cmp "$out/math.o" "$out/defaults.o"
./ava link "$out/main.o" "$out/defaults.o" "$out/old-client"
mkdir "$out/new"
cp "$out/defaults.ava" "$out/new/math.ava"
cp "$src/main.ava" "$out/new/main.ava"
./ava build "$out/new/main.ava" "$out/defaults.o" "$out/new-client"
```

`cmp` is silent. The original and relinked clients return 42. The rebuilt client uses the [new defaults](libraries/contracts/defaults.ava) and returns 65. Repeat with [one explicit field](libraries/contracts/explicit.ava) in place of `main.ava` to get 84 and 126.

Keep `"$out/main.o"`. Now compile [a second client](libraries/contracts/constant-only.ava) against the same original interface. It reads the defaults and does the multiplication itself. Does it need the provider at all?

```sh
cp "$src/constant-only.ava" "$out/"
./ava show ir "$out/constant-only.ava"
./ava emit obj "$out/constant-only.ava" "$out/local.o"
./ava link "$out/local.o" "$out/alone"
./ava emit obj "$src/reordered.ava" "$out/reordered.o" --as-library --module acme.math
./ava link "$out/local.o" "$out/reordered.o" "$out/local"
```

Both links succeed. The second client returns 42 either way. Look for the operands 2 and 4 in the IR. No call to `score` remains for the linker to resolve. Now try the original caller against the same reordered library. This command should fail with `Factors.scale vs Factors.bias`.

```sh
./ava link "$out/main.o" "$out/reordered.o" "$out/stale"
```

Compare [reordered fields](libraries/contracts/reordered.ava), [an extra method](libraries/contracts/method.ava) and [a mistake in the formula](libraries/contracts/formula.ava). The last two still link and return 42 and 78 respectively.

Finally, run `./ava show link-names examples/structures/libraries/callbacks/math.ava --as-library --module acme.math`. The [callback](libraries/callbacks/math.ava) mentions its owning type. Locate `b0` inside the first description of `Entry`, then [follow the call](libraries/callbacks/main.ava).

## Which 30 bytes did we keep?

Start again at the repository root. Compare [the original library](libraries/ranges/ranges.ava) with [one changed assignment](libraries/ranges/reversed.ava). Both implementations of `prefix(30)` return 30 bytes from the span `[10, 52)`. Can the caller tell which one it received?

Try both with the interpreter. Each copy of a client imports `"./ranges.ava"` from its own directory.

```sh
src=examples/structures/libraries/ranges
out=$(mktemp -d)
cp "$src/reversed.ava" "$out/ranges.ava"
for name in length-only prefix question limits
do
    cp "$src/$name.ava" "$out/"
    ./ava eval "$src/$name.ava"
    ./ava eval "$out/$name.ava"
done
```

| Client | Original | Changed | What did we observe? |
|---|---:|---:|---|
| [Length alone](libraries/ranges/length-only.ava) | 30 | 30 | Both `[10, 40)` and `[22, 52)` have length 30. |
| [Length and beginning](libraries/ranges/prefix.ava) | 30 | 2 | The suffix begins at 22. We asked for a prefix beginning at 10. |
| [Compare two spans](libraries/ranges/question.ava) | 2 | 0 | With the changed library both calculations give `[34, 52)`. Zero means the beginnings agree. |
| [Boundary cases](libraries/ranges/limits.ava) | 42 | 3 | The changed library puts the empty prefix at the wrong end and returns before the large requests. |

Now keep the caller fixed. In the same shell, compile the two libraries under the same module name and compare their generated interfaces. Compile [the second client](libraries/ranges/prefix.ava) just once.

```sh
mkdir "$out/first" "$out/last"
./ava emit obj "$src/ranges.ava" "$out/first/ranges.o" --as-library --module acme.ranges
./ava emit obj "$src/reversed.ava" "$out/last/ranges.o" --as-library --module acme.ranges
cmp "$out/first/ranges.ava" "$out/last/ranges.ava"
cp "$src/prefix.ava" "$out/first/"
./ava emit obj "$out/first/prefix.ava" "$out/prefix.o"
./ava link "$out/prefix.o" "$out/first/ranges.o" "$out/first/app"
./ava link "$out/prefix.o" "$out/last/ranges.o" "$out/last/app"
```

The interfaces compare equal and both links succeed. On Linux x86-64, check the two exit statuses.

```sh
for app in "$out/first/app" "$out/last/app"
do
    chmod +x "$app"
    code=0
    "$app" || code=$?
    echo "$code"
done
```

The same client gives 30 and 2. The signature tells the linker how to pass the span. Only the caller's check tells us whether the result begins at the requested byte.
