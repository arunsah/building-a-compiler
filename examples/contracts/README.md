# Constrained values and executable contracts

From the companion root, run `sh examples/contracts/check.sh`. It checks each top-level program in the interpreter, builds a separate executable, and runs the binaries on Linux x86-64. Each top-level program returns 42. The same driver checks expected failures and builds the library examples in temporary directories.

## Try these in order

1. Start with `./ava eval examples/contracts/orders.ava`. Exchange the two initialisers. Separate the order in which they produce effects from the order in which the candidate is checked.
2. Read `span.ava`, `nested.ava` and `region.ava`. Check `errors/field-path.ava` to see why reaching a field through an array still protects the rule. Compare `identity.ava` for the identities of two failures.
3. Compare `checked.ava` with `faults/entry.ava`. Use `method.ava` to combine a receiver, a default and an explicit context. `guards.ava` establishes the facts needed by a predicate on the path that reaches it.
4. Try `./ava show ir examples/contracts/swap.ava`. Follow the two saved entry values and the returned triple. Compare `fields.ava`, `count.ava` and `deferred.ava`. Look at the error path of `outcome.ava`.
5. Compare `generic.ava`, `traits.ava`, `closures.ava`, `counter.ava` and `callback.ava`. See the corresponding cases in `errors/`. Keep a fresh literal distinct from a function value created earlier.
6. Run the driver for `library/`. It generates the interface from a provider before compiling the client. It changes one helper without changing the function signature, then checks both a live call and a constant-only dependency.

Runtime instrumentation is on by default. `--contracts=off` leaves required constant evaluation, value validation, explicit checked invocations and ordinary safety checks in place. The object reader checks compatibility when using the Ava linker.

## What has to travel with a rule?

- The writable loop in `errors/iteration.ava` needs the same permission as an indexed store. Try the whole view with `[..]` too.
- Compare the two private functions in `errors/helpers`. A callback crossing files needs a self-contained agreement. Replace each call to `valid` in the contracts with the same explicit comparison to allow the transfer.
- In `library/folded` evaluate `127 + 1` first as `u8` and then as `i8`. The old client must reject the changed provider even after constant folding.
- Emit `library/constant.ava` as `units.o`. Its generated interface carries the computed private scalar constant. Changing that value requires the client to rebuild. The driver exercises all four cases.
