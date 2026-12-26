# Page allocation, scratch arenas and inspection

Lesson 37, Sections 13–15. Run from the companion root using the compiler and library from the same checkout.

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava run examples/providers/scratch.ava
./ava show ir examples/providers/trace.ava
./ava test examples/providers
sh examples/providers/check.sh
```

The driver also checks the eight rejected programs, the interpreter boundary, four scripted failure and progress cases, and the generated Linux executables. On Linux x86-64 it runs each executable and compares the report and image independently. Each successful `main` returns 42.

## 13. Which address must we give back to Linux?

[pages.ava](pages.ava) keeps two independent mappings live. The first grant needs 40 bytes at alignment 8,192. The private prefix and worst-case gap bring the upper bound to 8,247. The provider requests 12,288 bytes. The grant starts 4,096 or 8,192 bytes into that mapping. The two words immediately before it hold the original base and extent. Explicit release consumes the first block. A box in the other mapping still reads 42. Its destructor makes the second terminal attempt.

[Linux mapping operations](../../lib/std/os/linux/x86_64/mapping.ava) use private anonymous mappings on the Linux x86-64 target. Empty grants and layout failures need no OS call. `ava run` stops at a real mapping request. The test driver uses a temporary library copy for [scripted failures](script.inc). One byte of actual caller storage stands in for a successful mapping. The other request returns −12. The release operation returns −22. No failing kernel request is needed. An error consumes the ticket, increases attempts once and leaves confirmed reclamations unchanged. A failed automatic release preserves the saved result. Inspect `last_error()` on the original provider.

## 14. Which cursor advances?

[scratch.ava](scratch.ava) retains the first 1,024 bytes and retries a calculation in the suffix. The 2,049-byte request fails. The 2,048-byte retry fits exactly. The tests also cover the failed retry through the parent, a dedicated chunk that permits more parent allocations, absolute alignment of a nested child and an empty suffix.

[scanner.ava](scanner.ava) leaves `scan` and `evaluate` unchanged. Temporary arrays retire before the scratch loan ends. The same file supplies the scanner for [the Linux driver](linux.inc). Direct allocation makes two independent releases. Subdividing a single page-backed workspace makes one.

The [rejected examples](errors) test growth through a helper, overlapping children, escaping storage, an error payload, reset before cleanup, moving a live provider and resetting a traced provider. The compiler tracks which origins borrow the tail. Ordinary earlier owners permit disjoint growth, while an outstanding suffix prevents another grant through the parent.

## 15. Why are twelve bytes still reserved?

[trace.ava](trace.ava) stores a three-byte input and an eight-byte token in an aligned arena. The gap between them costs one byte. The third request fails. Follow `Box.drop` to the observed release route in `std/memory`. A fourth request can still fill the arena even when the event limit is three. The fixed history stores up to eight events. `missed()` counts further events independently of live bytes, failures and retirements. Empty grants may share an address. Their retirement uses ID zero because an address alone cannot distinguish them.

[forward.ava](forward.ava) deliberately refuses a request after obtaining a private block. The provider retires the private block internally. The trace must still receive exactly one notification for the earlier box.

[report.ava](report.ava) prints copied measurements on standard error. A question mark indicates an unavailable measurement. `Stats.format()` produces a stable report for resuming `Report.write`. The binary image on standard output contains 24 explicitly supplied bytes. `Image.dump` never reads expired grants or uninitialised padding. For both operations, add the error's `transferred` count to the starting offset before retrying the same snapshot. The scripted sink accepts the first two bytes and checks the remaining 22 individually.
