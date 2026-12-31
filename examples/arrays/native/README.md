# Native array storage and indexing

Run from the repository root. The test runner uses the interpreter. The assembly listing and executable use the x86-64 backend. Pick an unused output path for each build.

```sh
./ava test examples/arrays/native
./ava eval examples/arrays/native/saved.ava
./ava show ir examples/arrays/native/saved.ava
./ava show asm examples/arrays/native/saved.ava
./ava build examples/arrays/native/saved.ava saved
```

On Linux x86-64, run the executable and inspect its exit status.

```sh
chmod +x saved
./saved
echo "$?"
```

The status should be 49. For larger results the exit status preserves only the low eight bits.

## Which bytes survive?

| Source | Experiment | Result |
| --- | --- | ---: |
| [fresh](fresh.ava) | Look for a 48-byte frame and six repeated 32-bit stores. | 7 |
| [saved](saved.ava) | Find the 24-byte snapshot in a 96-byte frame. | 49 |
| [zero](zero.ava) | Clear 48 bytes and update the last integer. | 42 |
| [widths](widths.ava) | Check neighbouring bytes, signed 16-bit values and 64-bit stores. | 42 |
| [record](record.ava) | The four-byte field begins after a byte and three bytes of padding. | 42 |
| [variants](variants.ava) | Save a pair before replacing it with another variant. | 61 |
| [message](message.ava) | Extract a row from an enum payload. | 42 |
| [nested](nested.ava) | Index an array within a record within another array. | 42 |
| [empty](empty.ava) | A zero-byte fill still evaluates its seed. | 6 |
| [edge](edge.ava) | Two scalar slots and the array reach the 1 MiB reservation limit. | 42 |

## Which coordinate did we check?

| Source | Experiment | Result |
| --- | --- | ---: |
| [update](update.ava) | Exchange row and column only in the update to get 17. | 42 |
| [destination](destination.ava) | Changing the column inside the right operand leaves the destination intact. | 360 |
| [get](get.ava) | An invalid column selects the fallback. | 7 |
| [empty-get](empty-get.ava) | No element address is needed for an empty array. | 42 |
| [wide-bound](wide-bound.ava) | A unit array with a bound larger than a signed 32-bit immediate needs zero payload bytes. | 42 |
| [median](../median.ava) | Sort just the five observations. Sorting all 31 entries gives 0. | 140 |

## Where should execution stop?

Build [row](errors/row.ava), [column](errors/column.ava) and [divisor](errors/divisor.ava) separately. The first fails before the column expression, the second before the right operand, and the third reaches the zero divisor. Compare the source locations with the interpreter. Both [unit](errors/unit.ava) and [empty-index](errors/empty-index.ava) must check the coordinate even though their arrays occupy no bytes.

The [oversized frame](errors/frame.ava) adds one integer to the boundary example. Alignment brings the reservation to 1,048,592 bytes. The backend rejects it before writing an executable. The interpreter has a separate storage budget.
