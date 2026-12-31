# Proof, counterexample and unknown

Build `ava` alongside `lib` and `tools`. Normal compilation, execution and `show proof` need no solver. `verify` uses `python3` from PATH with the optional `z3-solver` package. We tested 4.15.4.0. For a separate local environment use the following commands from the companion root.

```sh
t=$(mktemp -d)
python3 -m venv "$t/solver"
. "$t/solver/bin/activate"
python3 -m pip install z3-solver==4.15.4.0
d=examples/verification
./ava show ir "$d/division.ava"
./ava show proof "$d/division.ava" > "$t/program.json"
./ava verify "$d/division.ava" divide --smt-dir "$t/questions"
./ava verify "$d/total.ava" जोड़
./ava verify "$d/digits.ava" decode
./ava verify "$d/bounded.ava" repeat --unroll 15
./ava verify "$d/cursor.ava" count --induct
./ava verify "$d/provider.ava" step --as-library
sh "$d/check.sh"
```

Choose a single retained concrete function. A proof applies to its checked runtime IR under the stated entry requirements, the modelled arithmetic and the supported control flow. An unmodelled operation on a reachable path, arbitrary input callback, unavailable implementation, exhausted budget or inconclusive solver response leaves the request open. Use `--budget` for instruction and query limits and `--timeout-ms` for individual solver requests.

* Status 0 denotes a proof within that model. Read whether the function has a postcondition.
* Status 1 denotes a counterexample. Try `./ava verify "$d/counterexamples/wrap.ava" next`, then `./ava eval "$d/experiments/report.ava"` to replay the failure.
* Status 2 denotes an unresolved request. Compare `repeat --unroll 14` with the bound above. Try `./ava verify "$d/limits/stalled.ava" count --induct` for a safe cursor whose progress remains unproved.

Induction here is restricted to one shared byte view, a single mutable usize and one simple loop header. Contents are modelled at logical indices under the assumption of a valid view. The tool does not establish memory ownership, external implementations, correctness of the translation or machine code. It never suppresses executable checks.

## Check the scope before reading the result

Try the inputs in `scope`. The command selects one retained top-level function in the requested source and prints its location. In `scope/target/client.ava` asking for `increment` returns unknown. The only retained implementation with that spelling belongs to an import. In `scope/target/local.ava` the local body is reachable and verification finds its error.

Compare `same-length.ava` with `different-lengths.ava`. Sharing the dimension ties the lengths together while leaving the bytes independent. Finally run `./ava verify examples/verification/scope/start.ava skip_first --induct`. The proposed invariant fails at entry on an empty input. This gives status 2. Running the program returns zero.
