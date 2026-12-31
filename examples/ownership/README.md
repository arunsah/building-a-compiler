# Who owns the ticket?

Lesson 37, Part A. Run the examples from the repository root with the matching `lib` directory. Tickets stand in for resources. The first examples count calls to `close` or `release`. The final Linux program owns a duplicate descriptor. `@move_only` prevents duplication. It schedules no automatic cleanup.

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava eval examples/ownership/ticket.ava
./ava test examples/ownership/ticket.ava
./ava show ir examples/ownership/one.ava
./ava eval examples/ownership/transfer.ava
./ava test examples/ownership/parts.ava
./ava test examples/ownership/arguments.ava
./ava test examples/ownership/flow.ava
./ava test examples/ownership/replacement.ava
./ava test examples/ownership/outcomes.ava
./ava test examples/ownership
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

## Who performs the last release?

Run `./ava test examples/ownership` for the positive tests. The invalid programs are in a separate directory. Compare [arguments.ava](arguments.ava), which counts explicit calls, with [construction.ava](construction.ava), whose tickets implement `Drop`. Both calls evaluate arguments in written order. If the second argument fails, the first ticket now has an owner responsible for cleanup.

| Program | `main` | Observation |
|---|---:|---|
| [Terminal attempt](terminal.ava) | 21 | A simulated failure exposes two attempts with late disarming and one with early disarming. |
| [Resumable writer](resume.ava) | 42 | Keep the writer and its byte position on a recoverable failure. A terminal error carries no writer. |
| [Explicit close](close.ava) | 42 | An actual hook retires unused tickets. Save the work error and close error independently. Follow an owning error through `?` and a retry. |
| [Partial construction](construction.ava) | 42 | Compare traces 1, 2 and 921. A complete envelope adds 8 before its fields retire in reverse declaration order. |
| [Deferred operations](deferred.ava) | 42 | Resolve the name when registering the action. Read the last digit when leaving. Save a loop or function result first. |
| [Deferred replacement](deferred-replacement.ava) | 12 | A deferred store retires the old ticket and installs the replacement. The remaining cleanup retires the new ticket. |
| [Explicit exits](exits.ava) | 42 | The trailing releases miss both early errors. Compare five explicit release sites with two shared ones. |
| [Automatic cleanup](cleanup.ava) | 42 | Early failure records 1. Propagation and success record 21. An early move gives 19 instead of 91. |
| [Return slots](return-slots.ava) | 42 | A deferred call overwrites both result registers. Inspect the saved two-word result and the larger result destination. |

```sh
./ava show ir examples/ownership/cleanup.ava
./ava show asm examples/ownership/return-slots.ava
./ava test examples/ownership/deferred-replacement.ava
./ava show ir examples/ownership/deferred-replacement.ava
```

In `work`, follow the result through the block parameters on the way to `return`. Both exit paths after the second acquisition share a call to the inner hook. All three paths share the outer hook. In `conditional` only one branch hands off the ticket early. The Boolean slot decides whether the final hook still needs to run.

In `change`, locate the first `Ticket.drop` before the second store into `local.0`. The next hook runs on the replacement. The trace is 12 even when the deferred store follows an explicit drop, since the old ticket is already gone. In `paired`, the last defer replaces 1 with 4, the neighbouring ticket retires 3, and the earlier defer replaces 4 with 2. The final cleanup retires 2. Both return paths produce the trace 1342 while returning different integers.

The counters in these examples are test instruments. Each raw pointer refers to a local integer kept alive until every ticket using it has retired. The compiler does not infer that guarantee from a raw pointer.

## Observing a real close on Linux x86-64

[descriptor.ava](descriptor.ava) borrows standard output and duplicates it. The hook attempts to close only the duplicate. The caller checks its counter, queries both descriptors and returns the saved 42. Run the generated executable with standard output open. `ava eval` stops at the first system call.

```sh
out=$(mktemp -d)
./ava build examples/ownership/descriptor.ava "$out/descriptor"
chmod +x "$out/descriptor"
"$out/descriptor"
echo "$?"
```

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
* [Calling a hook](errors/direct-hook.ava), [qualifying it](errors/qualified-hook.ava) or [saving it](errors/saved-hook.ava) cannot replace `drop(t)`. [Using t afterwards](errors/after-drop.ava) fails the ownership check.
* Check the [receiver](errors/hook-receiver.ava), [result](errors/hook-result.ava), [duplicate](errors/duplicate-hook.ava), [extra bound](errors/hook-conditional.ava), [partial implementation](errors/hook-partial.ava) and [Copy requirement](errors/hook-copy.ava).
* A deferred action must be a [call or block](errors/defer-expression.ava) that [returns void](errors/defer-value.ava). It cannot [register another action](errors/defer-nested.ava), [return](errors/defer-return.ava), [propagate](errors/defer-propagate.ava), [break](errors/defer-break.ava) or [continue](errors/defer-continue.ava) out of cleanup.
* Compare [taking an enclosing ticket](errors/defer-take.ava), [auditing a moved ticket](errors/defer-moved.ava) and [missing a replacement on just the error path](errors/defer-failure.ava). The last program would succeed if the replacement were guaranteed before the audit.

Part A starts with source modules. [Section 16](../providers/README.md#16-which-promises-cross-a-library-boundary) adds a generated destruction entry for a concrete resource returned to a separately compiled client. Generic hooks still require their source definition. Cleanup covers ordinary language exits. A fatal runtime failure can stop the program before any outstanding action runs.
