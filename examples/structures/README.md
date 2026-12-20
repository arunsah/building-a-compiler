# Structures

Run these commands from the repository root after building the compiler.

```sh
./ava run examples/structures/meaning.ava --no-prelude
./ava check examples/structures/span.ava --no-prelude
```

[meaning.ava](meaning.ava) prints 42. Look at the argument of `byte_count`. Why did the compiler let us count the bytes in a time interval?

In [span.ava](span.ava), change `byte_count(source_span)` to `byte_count(time_interval)` and check it again. Both fields still have type `u32`. The checker can now tell us that the argument has type `Interval` where the function expects `Span`.

At the end of Section 4, `type check ok` means the declarations and expressions passed the checker. Structure programs stop before required evaluation and IR generation. We can already inspect the choices the checker made.

## Which value goes where?

```sh
./ava show typed examples/structures/fields.ava --no-prelude
./ava show typed examples/structures/order.ava --no-prelude
```

In [fields.ava](fields.ava), find `field end [field 1]`. Its child reads `name end [binding 0]`. The first supplied expression reads the first local and supplies the second field.

In [order.ava](order.ava), `end` increments `start` before the shorthand reads it. Predict the difference between 50 and 5. Move `start,` above `end = ...` and inspect the tree again. The shorthand now reads 4. The field indices stay the same.

## What else can we check?

| Example | Try this |
| --- | --- |
| [flags.ava](flags.ava) | Compare the parentheses around the literal in the `if` condition with the argument list in the `while` condition. |
| [queue.ava](queue.ava) | Follow the forward reference from `Queue` to `Job`. Replace the field `run: fn(Queue) -> i32` with `owner: Queue` to see why the compiler rejects a cycle through stored values. |
| [job.ava](job.ava) | Find the type of `x` in `show typed`. Change 7 to 256 and check which field supplies the expected type. |
| [defaults.ava](defaults.ava) | Remove the default for `y` and check which construction first needs it. |

## Can a client construct every type it can name?

```sh
./ava check examples/structures/visibility/main.ava --no-prelude
./ava show typed examples/structures/visibility/main.ava --no-prelude
```

[The client](visibility/main.ava) constructs a `ByteRange` and stores it in a `ranges.Span`. The [folder import](visibility/api/exports.ava) gives the same declaration another name.

Now replace `ranges.cursor(span)` with `ranges.Cursor {}`. Both fields have defaults in [ranges.ava](visibility/ranges.ava), but only the defining module may initialise the private field. Restore the call and try reading `c.span.start` in place of `c.position`. Which step in the path fails?
