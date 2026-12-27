# How far can a byte reader advance?

Run `sh examples/encoding/check.sh` at the companion root. Choose a compiler
with `AVA=/path/to/ava`. Each main returns 42 after checking the intermediate
results. On Linux x86-64 the script runs the generated executables too.

| Start with | Change | Watch |
| --- | --- | --- |
| signed.ava | Read the last field as i8 and u8 | A failed read leaves the position unchanged |
| dot.ava, app.ava, token.ava | Append a raw header, an integer or a record | Reservation is separate from writing |
| sequence.ava, walk.ava, errors.ava | Remove the final byte | End of input, a broken value and a decoder that failed to advance differ |
| capacities.ava, edits.ava | Replace 127 with 128 | The tail moves one byte, even at the same item count |
| frames.ava, chunks.ava | Stop the stream midway through a field | Frame lengths and I/O progress count different bytes |
| attempt.ava, inline.ava, rollback.ava | Try the wrong format first | Only the trial reader advances |
| prefix.ava, records.ava, owner.ava | Clear the backing buffer early | A view and a reader both retain the loan |
| tail.ava | Fail after writing one byte | Only the successfully reported prefix becomes live |
| span.ava, two.ava, entry.ava | Start at a nonzero offset | The field retains the original input view |

The shared integer implementations in `lib/std/encoding/leb128` handle
both signs. The small `uleb128` module is specific to u32 lengths. Run
`python3 tools/generate_codecs.py` only when changing the registrations.
