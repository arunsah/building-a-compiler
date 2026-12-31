#!/bin/sh
# From the companion root. Only this driver needs the optional Python Z3 API.
set -eu
ava=${AVA:-./ava}
d=examples/verification
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
native=false
if [ "$(uname -s)-$(uname -m)" = Linux-x86_64 ]; then native=true; fi

expect() {
    wanted=$1
    text=$2
    shift 2
    status=0
    "$@" >"$t/report" 2>&1 || status=$?
    if test "$status" != "$wanted" || ! grep -Fq "$text" "$t/report"; then
        echo "Expected $wanted and '$text' from $*" >&2
        cat "$t/report" >&2
        exit 1
    fi
    tail -1 "$t/report"
}

check() {
    src=$1
    name=$2
    wanted=$3
    text=$4
    shift 4
    expect "$wanted" "$text" "$ava" verify "$d/$src.ava" "$name" "$@"
}
proof() {
    src=$1
    name=$2
    shift 2
    check "$src" "$name" 0 "proved: $name," "$@"
}

# Ordinary examples, including the generated native program on Linux.
for name in advance arithmetic bounded branches callback cursor digits division guards pair replacement signed total; do
    f=$d/$name.ava
    test "$("$ava" eval "$f")" = 42
    "$ava" build "$f" "$t/$name"
    if "$native"; then
        chmod +x "$t/$name"
        rc=0
        "$t/$name" || rc=$?
        test "$rc" = 42
    fi
done
test "$("$ava" eval "$d/experiments/exhaust.ava")" = 65280
for case in report witness; do
    expect 1 'postcondition failed' "$ava" eval "$d/experiments/$case.ava"
    if "$native"; then
        "$ava" build "$d/experiments/$case.ava" "$t/native-$case"
        chmod +x "$t/native-$case"
        expect 1 'postcondition failed' "$t/native-$case"
    fi
done

# Compare Lesson 31 unchanged and mutated in a new directory.
f=examples/testing/properties/division.ava
expect 0 '4 passed, 0 failed' "$ava" test "$f"
sed 's/while r >= d/while r > d/' "$f" > "$t/fault.ava"
expect 1 '1 passed, 3 failed' "$ava" test "$t/fault.ava"
grep -q 'actual   = 1022' "$t/report"
grep -q 'reduced = (1, 1)' "$t/report"

# A retained import is not a substitute for an unreachable local body.
check scope/target/client increment 2 'in the requested source'
check scope/target/client update 2 'in the requested source'
check scope/target/local increment 1 'postcondition failed'
proof scope/same-length scale
check scope/different-lengths scale 1 'postcondition failed'
expect 1 'incompatible dimension' "$ava" check "$d/scope/mismatch.ava"
check scope/start skip_first 2 'insufficient loop invariant for initialisation' --induct
test "$("$ava" eval "$d/scope/start.ava")" = 0
proof division divide --smt-dir "$t/smt"
python3 - "$t/smt" <<'PY'
from pathlib import Path
import sys, z3
files = list(Path(sys.argv[1]).glob('*-obligation.smt2'))
assert len(files) == 4
for path in files:
    solver = z3.Solver()
    solver.set(timeout=10000)
    solver.from_file(str(path))
    assert solver.check() == z3.unsat
PY
proof total जोड़
sed 's/(self as u16) + (rhs as u16)/(self + rhs) as u16/' "$d/total.ava" > "$t/late.ava"
test "$("$ava" eval "$t/late.ava")" = 42
expect 1 'counterexample: postcondition failed' "$ava" verify "$t/late.ava" जोड़
grep -q 'Δinput=' "$t/report"
grep -q 'café=' "$t/report"
proof digits decode
expect 0 'proved: decode,' "$ava" verify examples/contracts/outcome.ava decode
sed -e 's/let tens = read(a, 0)/let tmp = read(b, 1)/' \
    -e 's/let ones = read(b, 1)/let tens = read(a, 0)/' \
    -e 's/let tmp =/let ones =/' "$d/digits.ava" > "$t/reversed.ava"
test "$("$ava" eval "$t/reversed.ava")" = 42
expect 1 'counterexample: postcondition failed' "$ava" verify "$t/reversed.ava" decode
proof callback process
check callback visit 2 'indirect call'
sed 's/n + 2/n - 1/' "$d/callback.ava" > "$t/slower.ava"
test "$("$ava" eval "$t/slower.ava")" = 42
expect 1 'counterexample: postcondition failed' "$ava" verify "$t/slower.ava" process
grep -q 'fast=true' "$t/report"
proof branches distance
proof advance advance
proof signed quotient
proof pair parts
expect 0 'proved: exchange,' "$ava" verify examples/contracts/swap.ava exchange
sed 's/(a, b) = (b, a)/a = b\
    b = a/' examples/contracts/swap.ava > "$t/sequential.ava"
expect 1 'counterexample: postcondition failed' "$ava" verify "$t/sequential.ava" exchange
proof guards divides
proof provider step --as-library
for method in scale half both; do proof arithmetic "$method"; done
proof bounded repeat --unroll 15
proof limits/reconstruction repeat --unroll 15
proof cursor count --induct
grep -q 'termination by decreasing' "$t/report"
proof replacement upgrade
proof replacement old_client
proof replacement output_ok
proof counterexamples/weak share
check counterexamples/weak exact 1 'n=84'
check counterexamples/wrap next 1 'n=255'
check counterexamples/traps ratio 1 'x=-128, d=-1'
check counterexamples/traps zero 1 'zero divisor'
check counterexamples/traps shift 1 'invalid shift count'
check counterexamples/empty count 1 'bytes.len=0'
check counterexamples/remainder repeat 1 'postcondition failed' --unroll 15
check replacement input_lost 1 'callee precondition failed'
check replacement output_lost 1 'postcondition failed'
check bounded repeat 2 'unroll limit' --unroll 14
check limits/empty-domain impossible 2 'no admissible'
check limits/indirect apply 2 'indirect call'
check limits/external client 2 'no implementation'
check limits/recursive count 2 'recursive'
check limits/stalled count 2 'unknown: termination' --induct
grep -q 'read safety' "$t/report"
check limits/stride skip 2 'insufficient loop invariant' --induct
check division divide 2 'budget exhausted' --budget 1
check division missing 2 'one reachable'
expect 1 'requires enabled contracts' "$ava" show proof "$d/division.ava" --contracts=off

echo "Verified proofs, concrete counterexamples, unknowns, the 31 mutation and SMT replay. Native = $native"
