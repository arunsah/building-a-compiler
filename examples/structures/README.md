# Structures

Run these commands from the repository root after building the compiler.

```sh
./ava run examples/structures/meaning.ava --no-prelude
./ava check examples/structures/span.ava --no-prelude
./ava run examples/structures/span.ava --no-prelude
```

[meaning.ava](meaning.ava) prints 42. Look at the argument of `byte_count`. Why did the compiler let us count the bytes in a time interval?

In [span.ava](span.ava), change `byte_count(source_span)` to `byte_count(time_interval)` and check it again. Both fields still have type `u32`. The checker can now tell us that the argument has type `Interval` where the function expects `Span`.

Both original programs print 42. At the end of Section 7, `check ok` includes required evaluation. Supply every field, even if it declares a default. We can replace a whole value now. The next two sections cover assigning a named field and omitting a field with a default.

## Which value goes where?

```sh
./ava show typed examples/structures/fields.ava --no-prelude
./ava show eval-ir examples/structures/order.ava --no-prelude
./ava run examples/structures/order.ava --no-prelude
```

In [fields.ava](fields.ava), find `field end [field 1]`. Its child reads `name end [binding 0]`. The first supplied expression reads the first local and supplies the second field.

In [order.ava](order.ava), `end` increments `start` before the shorthand reads it. Find the store and the later load. The difference between 50 and 5 is 45. Move `start,` above `end = ...` and inspect the IR again. The shorthand now reads 4, giving 46.

## How large is a token?

```sh
./ava show layout examples/structures/layout.ava --no-prelude
./ava run examples/structures/layout.ava --no-prelude
```

In [layout.ava](layout.ava), `Token` occupies 16 bytes and `Reordered` occupies 12. Both contain the same field types. Find `entry.token.span.end` by adding 4, 4 and 4. The endpoint begins at byte 12 of the first entry and byte 36 of the second because each `Entry` occupies 24 bytes.

## Which differences reach the machine?

From the repository root, compare [width.ava](width.ava) and [ir/span.ava](ir/span.ava). Both evaluate the end before the start. Compare the types of the parameters, then compare the generated files.

```sh
out=$(mktemp -d)
./ava show eval-ir examples/structures/width.ava --no-prelude
./ava show eval-ir examples/structures/ir/span.ava --no-prelude
./ava build examples/structures/width.ava "$out/tuple" --no-prelude
./ava build examples/structures/ir/span.ava "$out/span" --no-prelude
cmp "$out/tuple" "$out/span"
```

For this pair `cmp` succeeds silently. To execute the generated file on Linux x86-64, run `chmod +x "$out/span"` and then `"$out/span"`. Inspect `echo $?` immediately afterwards for exit status 42. On either host, `./ava run examples/structures/ir/span.ava --no-prelude` prints 42.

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
./ava run examples/structures/calls/two.ava --no-prelude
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

## What else can we check?

| Example | Try this |
| --- | --- |
| [flags.ava](flags.ava) | Compare the parentheses around the literal in the `if` condition with the argument list in the `while` condition. |
| [queue.ava](queue.ava) | Follow the forward reference from `Queue` to `Job`. Replace the field `run: fn(Queue) -> i32` with `owner: Queue` to see why the compiler rejects a cycle through stored values. |
| [job.ava](job.ava) | Find the type of `x` in `show typed`. Change 7 to 256 and check which field supplies the expected type. |
| [defaults.ava](defaults.ava) | Inspect the field defaults with `show typed`. The two literals supply every coordinate explicitly. |

## Can a client construct every type it can name?

```sh
./ava check examples/structures/visibility/main.ava --no-prelude
./ava show typed examples/structures/visibility/main.ava --no-prelude
```

[The client](visibility/main.ava) constructs a `ByteRange` and stores it in a `ranges.Span`. The [folder import](visibility/api/exports.ava) gives the same declaration another name.

Now replace `ranges.cursor(span)` with `ranges.Cursor {}`. Both fields have defaults in [ranges.ava](visibility/ranges.ava), but only the defining module may initialise the private field. Restore the call and try reading `c.span.start` in place of `c.position`. Which step in the path fails?
