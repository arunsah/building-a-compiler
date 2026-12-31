# Arena reservations and owned values

Lesson 37, Sections 7–9. Build the compiler in the companion root with its matching `lib` directory.

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava eval examples/memory/boxes.ava
./ava show ir examples/memory/boxes.ava
./ava test examples/memory
sh examples/memory/check.sh
```

The script checks every program's return value, builds each executable and checks the specific diagnostics in [errors](errors). On Linux x86-64 it also runs the executables. Compare the full result of `placement` with its eight-bit exit status of 187.

For examples that cross function boundaries, see [Passing data between functions](../sharing/README.md). Compare a borrowed input, an owner returned on failure and a new array created two calls below its destination.

## Follow the bytes

| Section | Program | `main` | Experiment |
|---|---|---:|---|
| 7 | [placement](placement.ava) | 1211 | Compute two cursor positions, 12 and 11, by shifting the base one byte. |
| 7 | [arena](arena.ava) | 42 | Repeat the experiment with real reservations. Try an exact fit, a failed request, a zero-byte request and a strided view. |
| 8 | [separate](separate.ava) | 42 | Compare a loan of the cursor with a loan of the [whole arena](errors/whole-arena.ava). |
| 8 | [instances](instances.ava) | 84 | Override the contextual allocator for the middle call only. |
| 8 | [replacement](replacement.ava) | 42 | Replace the cursor. The second request reuses the first offset and the sum becomes 46. |
| 8 | [providers](providers.ava) | 42 | Count requests through a forwarding provider and check the actual layout before initialisation. |
| 9 | [receipts](receipts.ava) | 42 | Trace two release policies using caller-owned cells. |
| 9 | [boxes](boxes.ava) | 42 | Keep two boxes alive, then compare implicit cleanup with explicit release. |
| 9 | [origins](origins.ava) | 42 | Select one of two providers and follow a box inside an error through `?`. |
| 9 | [forwarding](forwarding.ava) | 42 | Drop one member of a returned pair and reset just its provider. |
| 9 | [payloads](payloads.ava) | 42 | Count destructor calls after failure, success, nested ownership and zero-byte allocation. |

## When can the arena be reset?

In [std/memory](../../lib/std/memory/memory.ava), `Arena.new` borrows a writable byte view. A reservation requires contiguous storage. `Box[T].new` uses the chosen allocator once, and the box retains the release policy of that instance. Reading `.value()` copies the contents when `T: Copy`. The box remains responsible for destroying its payload.

Run `./ava check examples/memory/errors/reset-after-read.ava`. Move `drop(item)` just before `arena.reset()` in a scratch copy and check it again. Dropping the last box ends the allocation dependency. The arena keeps its cursor until reset. Dropping the arena returns access to the original buffer.

Compare [conditional cleanup](errors/conditional-cleanup.ava) with `release_all` in [boxes](boxes.ava). One branch still owes a destructor in the first program. In the second, both successful requests are explicitly retired before the buffer is reused. Early returns still clean up live owners.

The checker follows provider dependencies across local calls and return values. It conservatively combines possible origins at joins, groups array elements and requires unrestricted access for unknown mutable calls. This checkpoint uses caller-provided storage and a bump arena. Individual deallocation remains a separate capability.
