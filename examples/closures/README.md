# Closures and callable values · Lesson 43

Run from the checkout root. Each complete example checks its own result and returns 42 on success.

~~~sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
sh examples/closures/check.sh ./ava
./ava show typed examples/closures/saved.ava --no-prelude
./ava show ir examples/closures/nested.ava --no-prelude
./ava show layout examples/closures/sizes.ava
~~~

## What gets saved?

In [saved](saved.ava), change the original threshold after constructing the predicate. Calling it with 19 distinguishes the two thresholds. In [nested](nested.ava), only the inner body mentions the threshold. Find the instruction that carries it through the outer call.

[Job](job.ava) keeps one field of a move-only value. [Paths](paths.ava) keeps three distinct matrix cells and a tuple component. The numbered fields in the IR distinguish repeated uses of the same name. [Sizes](sizes.ava) measures 4, 12 and 24 bytes for a cell, row and matrix. The layout query needs the prelude.

In [row](row.ava) and [reverse](reverse.ava), one access names an individual cell and another can reach any cell in its row. Both must use the same saved row. Keeping a separate copy of the cell would lose the update. In [lazy](lazy.ava) enable the access and find the bounds error. In [visits](visits.ava) inspect the two different constants in main after compile-time execution.

## What does an invocation need?

- [counter](counter.ava) adds to its own saved integer. [loan](loan.ava) updates a row in the caller. Move the write to row 1 to see the overlap diagnostic.
- [once](once.ava) transfers a ticket, while [cleanup](cleanup.ava) checks the order of two releases on normal completion, early return and a skipped call.
- [apply](apply.ava) uses a closure once and [evidence](evidence.ava) supplies a mutable operation to that same contract. [generic](generic.ava) infers the type of a plain generic function.
- [twice](twice.ava) needs two calls. [read](read.ava) only needs shared access. [choose](choose.ava) uses two independent concrete types.
- [scale](scale.ava) distinguishes an inherent method from an explicitly registered operation. [activate](activate.ava) chooses a scalar or matrix operation and infers the two dimensions at each matrix call.

## What survives a return?

- [factory](factory.ava) returns two independent thresholds. [keep](keep.ava) specialises one definition for integer and Boolean values. [borrowed](borrowed.ava) carries a caller loan through a generic field.
- [scores](scores.ava) changes the limit before the first pull. Run the five tests with `./ava test examples/closures/scores.ava`. [Two sensors](sensors/main.ava) own independent detectors from [one factory](sensors/rules.ava). [probe](sensors/probe.ava) alternates them at compile time.
- [sort](sort.ava) borrows a table and counts calls while preserving equal-key order. [addresses](addresses.ava), [handlers](handlers.ava), [records](records.ava), [stages](stages.ava) and [either](either.ava) compare storage choices.
- [registry](registry.ava) tries two failing capacities with two ownership policies. Follow the returned handler through a retry, then check growth, two calls and retirement of three allocations on clear.

## What crosses a boundary?

[forward](forward.ava) checks a generic factory through another generic definition. [aggregate](aggregate.ava) moves operations through an array, tuple and enum. [constant](constant.ava) keeps one call at runtime. [matrix](matrix.ava), [order](order.ava) and [table](table.ava) separate frame placement, evaluation order and read-only data. [pressure](pressure.ava) adds a sixth user argument to a call that already carries a receiver. [zero](zero.ava) still runs the expression that supplies a unit field.

Use a fresh output directory for the following checks.

~~~sh
out=$(mktemp -d)
sh examples/closures/c/check.sh ./ava "$out"
sh examples/closures/library/check.sh ./ava "$out"
./ava show asm examples/closures/pressure.ava --no-prelude
./ava show interface examples/closures/sensors/rules.ava --as-library --module acme.rules
~~~

The C check needs an x86-64 Linux C compiler or Clang with that target. Both scripts produce x86-64 Linux programs. On that target each exits 42 except `replaced`, which deliberately returns 0 after the engine changes its second input. [Library tests](library/check.sh) include an old client, a renamed capture, an incompatible field, the re-exported alias, a borrowed counter, a captured ticket and a source wrapper over the same compiled engine. Keep the C route synchronous and non-retaining.

[Two factories](library/methods.ava) both export `make`. Their environments each contain a single i32. The [client](library/compose.ava) distinguishes them by composing their results in both orders. Expect 41 when scaling first and 42 when shifting first.

Run [sensor controls](sensors/check.sh) for the separate totals, quota, reset, equality and skipped-tail cases. The main check already includes them.

## What the review checks distinguish

The main driver includes [the controls](review/control.sh) and [the regression cases](review/review.sh). Run either script from the checkout root with `./ava` as its argument.

- Keep both arenas alive while a registered action uses a captured box. On refusal only the original operation comes back. The driver uses `ava check` alone for the arena reset cases.
- Compare an indexed call with the named method. The [counter](review/evaluate.ava) changes once. The [numeric overloads](review/numeric.ava) still require a distinguishable input.
- Build the [two factories](review/factories.ava) in either order and link the same client object with both. The shared private name stays the same.
- Check ordinary invocation through a source import, a generated interface and a re-export. A generated invocation entry stays hidden from named lookup. A [public method named invoke](review/named.ava) supports both spellings.

On x86-64 Linux the regression driver also executes the original client, its relinked replacement and the public method client. Each exits with 42.
