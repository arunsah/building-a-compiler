# Owned arrays and the two-pass scanner

Lesson 37, Sections 10–12. Build the compiler with its matching `lib` directory. From the companion root run

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava eval examples/allocated/scanner.ava
./ava show ir examples/allocated/scanner.ava
sh examples/allocated/check.sh
```

The script runs the tests, checks each program's result, builds the Linux executables and checks each diagnostic in [errors](errors). On Linux x86-64 it also executes the generated programs. For `extents` the interpreter prints 264 and the Linux exit status is 8.

## Follow a single allocation

In [measurements](measurements.ava), `var values: [n?]i32 = array.filled(0)?` takes its extent from the immutable argument `n`. Writing `array.filled([n], 0i32)?` supplies the same information. A successful request fixes the shape. Moving the array transfers its data address, extents and retirement policy. Passing the field to `sum` borrows its elements.

[std/array](../../lib/std/array/array.ava) exposes the constructor. Its [implementation](../../lib/std/memory/memory.ava) checks the product, strides, byte count and granted layout before storing a copyable seed. All axes and the seed are evaluated once, even for an empty shape. A successful zero-byte request still retires once.

| Program | Result | What to look for |
|---|---:|---|
| [extent-result](extent-result.ava) | 42 | The compiler can wait for `N` before planning the payload of `Result[[N]i32, u8]`. |
| [extents](extents.ava) | 264 | One stable count supplies both views. The first addition wraps to 4 in `u8`. The second gives 260 in `i32`. |
| [checked](checked.ava) | 42 | A shape mismatch retires the pending arguments before the function can run. A successful call transfers both owners. |
| [measurements](measurements.ava) | 42 | A generic producer returns an owner inside a record. The reader borrows it. |
| [partial](partial.ava) | 21 | Stopping at the third ticket leaves two completed elements. The complete fixed array records 321. |
| [limits](limits.ava) | 42 | Compare count overflow, byte overflow, an empty axis and six zero-sized elements. |
| [shape](shape.ava) | 70 | Reuse 24 bytes. Element `[1, 0]` gives 40 in a 2 × 3 matrix and 30 in a 3 × 2 matrix. |
| [rows](rows.ava) | 42 | A dynamic outer axis and a fixed row use a checked index and a literal coordinate together. |
| [scanner](scanner.ava) | 42 | Two five-element owners survive `Result.Ok` and `map_err`. Both retire before reset. |

## Why retrying works

The scanner keeps tokens at source offsets 0, 1, 3, 5 and 6. The first attempt reports `Unexpected(6)`. Changing the last byte of `19 + 2x` to `3` gives 42 on the next attempt.

With an aligned start, 39 bytes grant nothing, 40 through 79 grant just the tokens, and 80 grant both arrays. The tests sweep every capacity from 0 through 96. Shifting the base by one byte moves the second threshold to 87. Inspect `arena.used()` and `arena.retired()` independently.

The script also runs two temporary variants. At 48 bytes the second reservation fails and the first retires. The driver returns −1. Without `defer workspace.reset()`, both reservations retire but only 16 bytes remain for the retry. The driver returns −2. Reset is appropriate here because the workspace belongs to one attempt at a time.
