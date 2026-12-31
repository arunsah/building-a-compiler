# Passing and returning arrays

Run these commands from the repository root. The interpreter shows the answer. The assembly listing shows how the arguments cross the call boundary.

```sh
./ava test examples/arrays/calls
./ava eval examples/arrays/calls/split.ava
./ava show ir examples/arrays/calls/split.ava
./ava show asm examples/arrays/calls/split.ava
./ava build examples/arrays/calls/split.ava split
```

On Linux x86-64, run `chmod u+x split`, then `./split` and `echo $?`. The exit status should be 42.

## Where does byte nine go?

In [split](split.ava), five integers occupy the first five argument registers. Both calls evaluate the argument of type `[100]void`. It takes no register. The first eight bytes of `data` travel in `r9`. The last byte and the contextual argument `delta` travel in separate stack slots.

| Value | Caller | Callee |
|---|---|---|
| First eight bytes | `r9` | `r9` |
| Ninth byte, 40 | `[rsp]` | `[rbp + 16]` |
| Delta, 2 | `[rsp + 8]` | `[rbp + 24]` |

Look for 42 in the low byte of `rdx` on return. The other seven bytes of that word are zero. The caller stores only one byte from it.

## What changes at seventeen bytes?

Ava passes a stable input address in one argument location. A mutable parameter gets its own writable copy. For a wide result, the caller supplies a separate destination in `r10`. The callee saves that address before another call or a Linux request can overwrite it.

| Example | What to check | Result |
|---|---|---:|
| [split](split.ava) | Both call forms update the ninth byte and leave the original unchanged. | 42 |
| [tails](tails.ava) | Both words arrive on the stack. The last seven bytes include a final 255. | 42 |
| [cells](cells.ava) | Two padded cells occupy sixteen bytes. An optional nine-byte array includes a tag. | 42 |
| [snapshot](snapshot.ava) | A later argument changes the local to 99. The first argument still contains 10. | 12 |
| [wide](wide.ava) | The mutable parameter changes to 99 while the caller keeps 42. | 42 |
| [bump](bump.ava) | The two results begin with 12 and 42. The caller keeps 30. | 54 |
| [results](results.ava) | A second call through a function value leaves the first result intact. | 42 |
| [forward](forward.ava) | A recursive call forwards the input address through a stack slot. | 42 |
| [message](message.ava) | A record and its enclosing enum each carry an array. | 42 |
| [product](product.ava) | Compare a 16-byte matrix returned in two registers with a 24-byte matrix written to the caller. | 154 |

Build [array-result](../../syscalls/array-result.ava) separately for Linux x86-64. Its fourth syscall argument deliberately reuses `r10`. The native program exits with 42. The interpreter stops at the Linux request.
