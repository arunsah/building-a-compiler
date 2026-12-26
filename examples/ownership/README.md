# Who owns the ticket?

Lesson 37, Sections 1–3. Run the examples from the repository root with the matching `lib` directory. Tickets stand in for resources. The examples record calls to `close` or `release` without opening a real handle. `@move_only` prevents duplication. It schedules no automatic cleanup.

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava run examples/ownership/ticket.ava
./ava test examples/ownership/ticket.ava
./ava show ir examples/ownership/one.ava
./ava run examples/ownership/transfer.ava
./ava test examples/ownership/parts.ava
./ava test examples/ownership/arguments.ava
./ava test examples/ownership/flow.ava
./ava test examples/ownership/replacement.ava
./ava test examples/ownership/outcomes.ava
```

| Program | `main` | What to look for |
|---|---:|---|
| [Ticket](ticket.ava) | 2 | The original ticket is copyable. Both copies carry the same number. The tests count close attempts on both paths. |
| [One element](one.ava) | 42 | Compare `array [1]Ticket` and `fill [1]Ticket` in the IR. Only the literal can take a unique ticket. |
| [Transfer](transfer.ava) | 63 | Two calls borrow the ticket. The final call takes it by value. |
| [Parts](parts.ava) | 42 | Split a whole pair, copy one integer field, match a payload and exchange two owners. |
| [Arguments](arguments.ava) | 0 | A failed second argument skips the call. Compare the explicit releases in the staged versions. |
| [Flow](flow.ava) | 42 | Follow a binding through the last use of a loan, a returning branch and a loop. |
| [Replacement](replacement.ava) | 72 | Compare a right-hand side that leaves the old ticket alone with one that takes it as argument one. |
| [Outcomes](outcomes.ava) | 42 | An error gives the ticket back to the caller. The other path records the release before returning. |

## Reverse the written arguments

In [arguments.ava](arguments.ava), change only the call in `main`. Run `./ava show ir examples/ownership/arguments.ava` and compare the operands of `consume`. The tests record both the acquisition attempts and the trace. A 9 marks entry into the callee. It explicitly releases `b` before `a`.

| Call | Attempts | Trace |
|---|---:|---:|
| `prepare(2, order, trace)` | 12 | 0 |
| `staged(2, order, trace)` | 12 | 1 |
| `staged_reversed(1, order, trace)` | 21 | 2 |
| `prepare(0, order, trace)` | 12 | 921 |
| `reversed(0, order, trace)` | 21 | 921 |

## Programs the checker rejects

Check these files separately. Each command should exit with status 1. Compare the failing use with the source location in the note.

```sh
./ava check examples/ownership/errors/duplicate.ava
./ava check examples/ownership/errors/named.ava
./ava check examples/ownership/errors/continue.ava
./ava check examples/ownership/errors/pending.ava
```

* [Duplicate](errors/duplicate.ava) needs a core `Copy` bound even when unused. [Shadow](errors/shadow.ava) and [explicit implementation](errors/explicit.ava) show why the trait's identity matters.
* [Empty](errors/empty.ava) could contain a ticket. [Marked enum](errors/marked-enum.ava) has an explicit restriction even though both variants are empty.
* [Borrowed field](errors/borrowed-field.ava), [partial move](errors/partial.ava), [indexed element](errors/index.ava) and [fill](errors/fill.ava) require copyable values.
* [Branch](errors/branch.ava) and [continue](errors/continue.ava) reach a read without a live ticket on every path. Compare the returning branch and the reinitialisation in [flow](flow.ava).
* [Named arguments](errors/named.ava) take the same ticket twice. [Returning the previous value](errors/returned.ava) tries to read an argument that has already moved.
* [Reader](errors/borrowed.ava), [view](errors/view.ava) and [pending loan](errors/pending.ava) keep access to the original storage. [Guard](errors/guard.ava) must leave a payload available if the guard fails.
* [Forwarded](errors/forwarded.ava) consumes a contextual provider twice. [Borrowed provider](errors/borrowed-provider.ava) tries to transfer ownership through a loan.
