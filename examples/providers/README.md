# Allocation providers and separately compiled owners

Lesson 37, Sections 13–17. Run from the companion root using the compiler and library from the same checkout.

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava eval examples/providers/scratch.ava
./ava show ir examples/providers/trace.ava
./ava test examples/providers
sh examples/providers/check.sh
```

The driver also checks the eight rejected programs, the interpreter boundary, four scripted failure and progress cases, and the generated Linux executables. On Linux x86-64 it runs each executable and compares the report and image independently. The [library driver](check-boundary.sh) also checks compatible replacements, rejected interfaces and changes of ownership contract. Run it separately for just Sections 16–17.

## 13. Which address must we give back to Linux?

[pages.ava](pages.ava) keeps two independent mappings live. The first grant needs 40 bytes at alignment 8,192. The private prefix and worst-case gap bring the upper bound to 8,247. The provider requests 12,288 bytes. The grant starts 4,096 or 8,192 bytes into that mapping. The two words immediately before it hold the original base and extent. Explicit release consumes the first block. A box in the other mapping still reads 42. Its destructor makes the second terminal attempt.

[Linux mapping operations](../../lib/std/os/linux/x86_64/mapping.ava) use private anonymous mappings on the Linux x86-64 target. Empty grants and layout failures need no OS call. `ava eval` stops at a real mapping request. The test driver uses a temporary library copy for [scripted failures](script.inc). One byte of actual caller storage stands in for a successful mapping. The other request returns −12. The release operation returns −22. No failing kernel request is needed. An error consumes the ticket, increases attempts once and leaves confirmed reclamations unchanged. A failed automatic release preserves the saved result. Inspect `last_error()` on the original provider.

## 14. Which cursor advances?

[scratch.ava](scratch.ava) retains the first 1,024 bytes and retries a calculation in the suffix. The 2,049-byte request fails. The 2,048-byte retry fits exactly. The tests also cover the failed retry through the parent, a dedicated chunk that permits more parent allocations, absolute alignment of a nested child and an empty suffix.

[scanner.ava](scanner.ava) leaves `scan` and `evaluate` unchanged. Temporary arrays retire before the scratch loan ends. The same file supplies the scanner for [the Linux driver](linux.inc). Direct allocation makes two independent releases. Subdividing a single page-backed workspace makes one.

The [rejected examples](errors) test growth through a helper, overlapping children, escaping storage, an error payload, reset before cleanup, moving a live provider and resetting a traced provider. The compiler tracks which origins borrow the tail. Ordinary earlier owners permit disjoint growth, while an outstanding suffix prevents another grant through the parent.

## 15. Why are twelve bytes still reserved?

[trace.ava](trace.ava) stores a three-byte input and an eight-byte token in an aligned arena. The gap between them costs one byte. The third request fails. Follow `Box.drop` to the observed release route in `std/memory`. A fourth request can still fill the arena even when the event limit is three. The fixed history stores up to eight events. `missed()` counts further events independently of live bytes, failures and retirements. Empty grants may share an address. Their retirement uses ID zero because an address alone cannot distinguish them.

[forward.ava](forward.ava) deliberately refuses a request after obtaining a private block. The provider retires the private block internally. The trace must still receive exactly one notification for the earlier box.

[report.ava](report.ava) prints copied measurements on standard error. A question mark indicates an unavailable measurement. `Stats.format()` produces a stable report for resuming `Report.write`. The binary image on standard output contains 24 explicitly supplied bytes. `Image.dump` never reads expired grants or uninitialised padding. For both operations, add the error's `transferred` count to the starting offset before retrying the same snapshot. The scripted sink accepts the first two bytes and checks the remaining 22 individually.

## 16. Which promises cross a library boundary?

Generate [the provider](boundary/delivery.ava) and compile [the client](boundary/client.ava) against its interface. These commands use a fresh directory so that no hand-written source file is replaced.

```sh
work=$(mktemp -d)
cp examples/providers/boundary/client.ava "$work/"
./ava emit obj examples/providers/boundary/delivery.ava "$work/storage.o" --as-library --module acme.storage
cat "$work/storage.ava"
./ava emit obj "$work/client.ava" "$work/client.o"
./ava link "$work/client.o" "$work/storage.o" "$work/answer"
sh examples/providers/check-boundary.sh
```

The compiler infers `@ownership("v1.i0.g2.vOk.p0.r2.t0.end")` on `deliver`. This is generated format 11 metadata. Number the ordinary parameters first, followed by the contextual parameters. The masks are decimal. Bit 0 denotes `n`, bit 1 denotes `output` and bit 2 denotes `scratch`.

| Field | Meaning |
| --- | --- |
| `i0` | Neither provider may be invalidated, including during cleanup |
| `g2` | Parameter 1 may grow |
| `vOk.p0` | Follow the first payload of `Ok` |
| `r2` | Keep parameter 1 and its backing alive |
| `t0` | This owner leaves room for disjoint growth |
| `end` | Finish this field |

Compare `lend`, whose `t1` requires the unused suffix of parameter 0. The [scratch client](boundary/loan.ava) can read an older box while its child is live. The [array client](boundary/array.ava) obtains an arena over its own backing and receives an owned array. The [variant client](boundary/variants.ava) can reset a different arena in each arm. Imported calls substitute the actual arguments at these positions, including calls through a known function value. A callback with an unknown target still needs unrestricted mutable access.

Try changing `pack(n)` to `pack(n + 1)`. The old client now returns 43. Switching `output` to `scratch` instead changes the contract in the symbol. The linker rejects the old caller. With the new interface the checker points to `second.reset()`. The script also changes just the origin while preserving both growth permissions, and tests a deferred reset.

The [ticket](boundary/ticket.ava) has a private hook and a box field. The [consumer](boundary/retire.ava) moves the ticket and lets the last owner leave scope. On Linux the hook prints `T` while the field is still live. The field then retires exactly once. The provider emits a hidden entry that consumes the complete ticket. Replacing the hook body can change the marker to `U`. Adding or removing the hook changes the link identity independently of `@move_only`.

The generated interface imports `std/memory` to share the library declarations and their source-defined generic hooks. User-defined generic destruction hooks also require their source. Published allocator contracts support up to 32 formal positions. Array elements share an origin summary and very wide subtrees use conservative combined dependencies. The checker rejects missing or malformed summaries.

## 17. Which operation should we retry?

The [scanner](scanner.ava) borrows retained input. `dedicated` resets its private arena after the arrays retire. `retry` makes one further attempt with a caller-selected provider only for `Storage(Full)`. A diagnosed `Unexpected(6)` returns immediately. With only 48 bytes, storage fails before the character can be diagnosed. Evaluation then runs on the second attempt.

```sh
./ava test examples/providers/scanner.ava
./ava show ir examples/providers/scanner.ava
```

The tests sweep capacities 0 through 96 at two base alignments with a one-event log. The first successful capacities are 80 and 87. The [Linux driver](linux.inc) observes two confirmed mapping releases for direct allocation and one for a shared workspace. A three-event trace misses one retirement on the page-backed retry, while both releases still succeed.

[One client](boundary/next-read.ava) links with three versions of `calculate`. Every owner dies inside the provider, so all three produce the same format 9 interface. Seven bytes may already contain `19 + 23`. A read into one more writable byte distinguishes EOF, a space and another digit. The demonstration accepts up to eight bytes and checks for a ninth. A future growing collection will need to preserve its prefix and the allocator selected at construction when requesting more space.
