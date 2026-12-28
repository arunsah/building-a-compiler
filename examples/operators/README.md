# From a spelling to a call

Run sh examples/operators/check.sh from the root. Set AVA to a separate compiler path if needed. Linux x86-64 also executes each generated program and the linked client.

* aliases.ava checks source identifiers, NFC lookup and the built-in comparisons. unicode.ava defines the operations used by main later in the file.
* grouping.ava distinguishes 14 from 20. order.ava distinguishes grouping from evaluation order. prefix.ava declares a prefix operation.
* geometry/ imports a Point and uses two spellings for its public method. Compare errors/hidden.ava with the selected import.
* scale.ava selects an associated result through a generic bound. quotient.ava returns an ordinary Result. update.ava changes the index and the destination while computing the right operand.
* stream.ava combines a new cursor, a predicate capturing a threshold and a fold. library/ exports a concrete function whose implementation uses a private operator.

Try ./ava show ir examples/operators/unicode.ava. The two calls inside main still have ordinary function indices.
