# Passing data between functions

Lesson 37 · Section 9 and Appendix AH

Start with [values.ava](values.ava). A child returns an array, a second child edits its own copy, and a third writes into the original. None of the three needs an allocator. Compare that with [ancestor.ava](ancestor.ava), where one function creates an owned array of runtime length and two others merely use it.

## Run the examples

From the companion root, with the matching `lib` directory beside the compiler, run

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava eval examples/sharing/values.ava
./ava eval examples/sharing/ancestor.ava
./ava test examples/sharing
sh examples/sharing/check.sh
```

The [script](check.sh) runs the tests and checks each program below. Each successful `main` returns 42. The script builds Linux x86-64 executables on both hosts and runs them on Linux x86-64. The interpreter stops at the Linux mapping call in `pages.ava`. Its test uses an arena to exercise the same generic constructor. The script also checks the expected diagnostics and runs the [separate compilation checks](../providers/check-boundary.sh).

## What should cross the call?

| Caller’s intention | Program | What to observe |
| --- | --- | --- |
| Get a fixed result or let a child change existing storage | [values](values.ava) | `complete_copy` returns `[19, 23]` while the caller still has `[19, 0]`. Only `complete_in_place` changes the caller’s second element. |
| Read the same row twice, then update two cells | [views](views.ava) | The child returns index 1. The caller borrows that row twice. After the last read, the cells change from `[19, 23]` to `[20, 22]`. |
| Inspect a child’s temporary data | [visitor](visitor.ava) | The callback runs while the row lives. The sum 42 or difference 4 can leave the call. |
| Hand over an existing owner and get it back on failure | [transfer](transfer.ava) | `relay` moves the same box. `Err` hands it back with zero retirements. The successful retry consumes it and the count reaches one. |
| Create a new owner two calls below its destination | [ancestor](ancestor.ava) | The grandparent supplies the arena once. The child allocates eight bytes. `fill` and `sum` only borrow. After `drop`, the grandparent can reset. |
| Use caller storage with a local allocator | [backing](backing.ava) | Save 19 by value. Reuse the bytes through a new arena and read 23. A helper can also return an unused arena over caller storage. |
| Change the source of the bytes | [pages](pages.ava) | The child releases one mapping locally. The parent releases the other after receiving the box. Each provider confirms one release. |
| Keep several allocations alive under one allocator | [boxes](../memory/boxes.ava) | The second request leaves the first readable. Both owners retire before reset. |
| Return owners from two allocators | [two-providers](two-providers.ava) | Releasing the right box permits resetting its arena while the left box lives. When the second request fails, an older allocation survives. |
| Lend unused capacity temporarily | [scratch](../providers/scratch.ava) | A 3,073-byte attempt fails in a 3,072-byte suffix. The exact retry succeeds. The oldest 1,024 bytes remain reserved. |
| Grow an array while preserving the old contents on failure | [growth](growth.ava) | The old eight bytes and the new twelve must coexist. Compare the tests with 19 and 20 available bytes. |
| Pass a record of owners between two helpers | [scanner](../allocated/scanner.ava) | `scan` receives an allocator and returns two arrays inside `Scan`. `evaluate` borrows the record. `19 + 2x` fails at offset 6. After cleanup, `19 + 23` succeeds. |

When reading a call, ask who owns the result, who can still use the input, and which allocator and backing must remain live until cleanup. A function can consume an existing owner without taking an allocator argument. The owner already carries the information needed to retire its allocation.

## Change one condition

Each link below opens a program that must fail. Run an individual case with `./ava check examples/sharing/errors/local-policy.ava`. Read the diagnostic before comparing it with the working program.

| Change | Why it fails | Working alternative |
| --- | --- | --- |
| Return a [local reference](errors/returned-local.ava) or [input reference](errors/returned-reference.ava) | The local would expire. Scalar reference results remain restricted. Lesson 47 supports a [shared row](returned-view.ava) from one live input. | [Run a visitor](visitor.ava) or [return a position](views.ava). |
| Give [both writers the same cell](errors/overlap.ava) | Both arguments need exclusive access during the call. | [Borrow distinct cells](views.ava). |
| Use [both names after a move](errors/two-owners.ava) | Only the destination owns the box. | [Return the owner for retry](transfer.ava). |
| [Replace](errors/replace-borrowed.ava) or [move](../allocated/errors/borrowed.ava) a borrowed owner | The earlier loan is still needed. | [Finish copying before dropping the old owner](growth.ava). |
| Return a box tied to a [local policy over caller bytes](errors/local-policy.ava) or [local page allocator](errors/local-pages.ava) | The allocator needed for release disappears. | [Return a copied value](backing.ava) or [choose the provider in the caller](pages.ava). |
| Return a [local box](../memory/errors/escape.ava), [error carrying it](../memory/errors/escape-error.ava), [tuple containing a local array](../allocated/errors/escape-tuple.ava) or [arena over local bytes](../memory/errors/escape-backing.ava) | Wrapping an owner or returning the arena cannot extend the backing’s lifetime. | [Forward an ancestor’s allocator](ancestor.ava). |
| [Reset](../memory/errors/reset-after-read.ava) or [move](../memory/errors/move-provider.ava) an allocator while an owner lives | Finishing a read leaves the release obligation outstanding. | [Retire the dependent owner first](two-providers.ava). |
| [Write to the backing](../memory/errors/write-backing.ava) or [create a second arena over it](../memory/errors/second-arena.ava) | The first arena still has a live grant in those bytes. | [Reuse backing after cleanup](backing.ava). |
| [Return an owner from a scratch arena](../providers/errors/escape.ava) or [grow the parent into its lent suffix](../providers/errors/grow.ava) | The child’s temporary region cannot support either use. | [Return a computed value and end the scratch phase](../providers/scratch.ava). |

## When the provider lives in another module

The [variant client](../providers/boundary/variants.ava) receives a box from one of two arenas. On success it resets the second arena and reads 23. On the retry path it resets the first and reads 19. The generated interface must preserve which result depends on which arena. Run the script above to generate the interface and link the client.

## Limits of the examples

- Two readers in `views.ava` borrow from one owner. Keeping data in two independently owned caches would require separate copies or a future shared ownership API.
- `growth.ava` explicitly requests a replacement. A future list would select its allocator at construction and use it internally on growth. An index can be reused after a prefix-preserving copy. Inserting or removing elements may change what the index denotes.
- All calls here are synchronous. A callback that runs after `with_row` returns would need longer-lived storage. These examples grant no permission to send a borrow to another thread.
