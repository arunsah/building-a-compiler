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
