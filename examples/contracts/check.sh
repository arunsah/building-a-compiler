#!/bin/sh
# Run from the companion root with a strict build of ava.
set -eu
ava=${AVA:-./ava}
d=examples/contracts
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
native=false
if [ "$(uname -s)-$(uname -m)" = Linux-x86_64 ]; then native=true; fi
execute() {
    if "$native"; then
        chmod +x "$1"
        status=0
        "$1" || status=$?
        test "$status" = 42
    fi
}
count=0
for f in "$d"/*.ava; do
    count=$((count+1))
    echo "Checking $f"
    test "$("$ava" eval "$f")" = 42
    "$ava" build "$f" "$tmp/demo$count"
    execute "$tmp/demo$count"
done
expect_error() {
    message=$1
    shift
    status=0
    "$@" > "$tmp/log" 2>&1 || status=$?
    if test "$status" != 1 || ! grep -Fq "$message" "$tmp/log"; then
        echo "Expected $message from $*" >&2
        cat "$tmp/log" >&2
        exit 1
    fi
}
reject() { expect_error "$2" "$ava" check "$d/errors/$1.ava"; }
reject bad-constant 'required constant violates a constraint'
reject constant 'postcondition failed'
for name in direct loan local field-path; do reject "$name" 'field participates in a constraint'; done
reject entry-fact 'establish a nonzero divisor'
reject iteration 'field participates in a constraint'
sed 's/row.a {/row.a[..] {/' "$d/errors/iteration.ava" > "$tmp/view.ava"
expect_error 'field participates in a constraint' "$ava" check "$tmp/view.ava"
sed 's/for v in \&mut row.a { v = 3 }/for v in row.a { let copy = v }/' "$d/errors/iteration.ava" > "$tmp/read.ava"
test "$("$ava" eval "$tmp/read.ava")" = 12
reject helpers/main 'callback contracts differ'
reject existing 'callback contracts differ'
reject hidden 'hidden closure state'
reject increment 'predicate helper needs independent'
reject late 'establish a nonzero divisor'
reject mismatch 'callback contracts differ'
reject recursion 'recursive predicate helper'
reject signed 'exclude signed minimum'
reject snapshot 'old needs an independent value'
reject snapshot-binder 'already available at entry'
reject trait 'contract differs from the trait requirement'
for name in entry exit inherited; do
    msg='postcondition failed'
    if test "$name" = entry; then msg='precondition failed'; fi
    f="$d/faults/$name.ava"
    expect_error "$msg" "$ava" run "$f"
    "$ava" build "$f" "$tmp/$name"
    if "$native"; then
        chmod +x "$tmp/$name"
        expect_error "$msg" "$tmp/$name"
    fi
done
expect_error 'postcondition failed' "$ava" check "$d/errors/constant.ava" --contracts=off
expect_error 'requires enabled contracts' "$ava" check "$d/callback.ava" --contracts=off
test "$("$ava" eval "$d/faults/entry.ava" --contracts=off)" = 16
for name in checked span; do
    test "$("$ava" eval "$d/$name.ava" --contracts=off)" = 42
done
echo 'Checking separate compilation and folded dependencies'
library() { "$ava" emit obj "$1" "$tmp/$2.o" --module acme.units --as-library "$3"; }
library "$d/library/units.ava" units --contracts=on
library "$d/library/units.ava" off --contracts=off
sed 's/x <= 100/x <= 90/' "$d/library/units.ava" > "$tmp/input.ava"
library "$tmp/input.ava" helper --contracts=on
sed 's/result \* d == n/n == result * d/' "$d/library/units.ava" > "$tmp/equiv.ava"
library "$tmp/equiv.ava" rewrite --contracts=on
sed 's/start <= end/start < end/' "$d/library/units.ava" > "$tmp/rule.ava"
library "$tmp/rule.ava" change --contracts=on
for name in client folded; do
    cp "$d/library/$name.ava" "$tmp"
    "$ava" emit obj "$tmp/$name.ava" "$tmp/$name.o"
    "$ava" link "$tmp/$name.o" "$tmp/units.o" "$tmp/$name"
    execute "$tmp/$name"
    for other in change helper; do
        expect_error 'incompatible contract' "$ava" link "$tmp/$name.o" "$tmp/$other.o" "$tmp/bad"
    done
    expect_error 'missing contract provider' "$ava" link "$tmp/$name.o" "$tmp/missing"
done
expect_error 'incompatible contract' "$ava" link "$tmp/client.o" "$tmp/rewrite.o" "$tmp/stale"
expect_error 'contract checks disabled' "$ava" link "$tmp/client.o" "$tmp/off.o" "$tmp/unchecked"
"$ava" emit obj "$tmp/client.ava" "$tmp/relaxed.o" --contracts=off
"$ava" link "$tmp/relaxed.o" "$tmp/off.o" "$tmp/relaxed"
execute "$tmp/relaxed"
"$ava" link "$tmp/folded.o" "$tmp/rewrite.o" "$tmp/unused"
execute "$tmp/unused"
"$ava" emit obj "$d/library/steps.ava" "$tmp/steps.o" --as-library --module acme.steps
grep -Fq 'checked fn(' "$tmp/steps.ava"
cp "$d/library/steps-client.ava" "$tmp"
"$ava" emit obj "$tmp/steps-client.ava" "$tmp/driver.o"
"$ava" link "$tmp/driver.o" "$tmp/steps.o" "$tmp/steps"
execute "$tmp/steps"
expect_error 'requires enabled contracts' "$ava" check "$tmp/steps-client.ava" --contracts=off
sed 's/n < 100/n < 99/' "$d/library/steps.ava" > "$tmp/different.ava"
"$ava" emit obj "$tmp/different.ava" "$tmp/new.o" --as-library --module acme.steps
expect_error 'incompatible contract' "$ava" link "$tmp/driver.o" "$tmp/new.o" "$tmp/conflict"
cat > "$tmp/legacy.ava" <<'END'
unsafe extern "ava" module "acme.units" {
    fn portion(n: u32, d: u32) -> u32
}
fn main() -> i32 { portion(84, 2) as i32 }
END
"$ava" emit obj "$tmp/legacy.ava" "$tmp/legacy.o"
expect_error 'missing contract expectation' "$ava" link "$tmp/legacy.o" "$tmp/units.o" "$tmp/unaware"
# Folded clients still depend on field types and the values used by helpers.
for ty in unsigned signed; do
    mkdir "$tmp/$ty"
    "$ava" emit obj "$d/library/folded/$ty.ava" "$tmp/$ty/l.o" --as-library --module acme.l
    cp "$d/library/folded/client.ava" "$tmp/$ty/"
done
"$ava" emit obj "$tmp/unsigned/client.ava" "$tmp/limit.o"
"$ava" link "$tmp/limit.o" "$tmp/unsigned/l.o" "$tmp/limit"
expect_error 'required constant violates' "$ava" check "$tmp/signed/client.ava"
expect_error 'incompatible contract' "$ava" link "$tmp/limit.o" "$tmp/signed/l.o" "$tmp/mixed"
mkdir "$tmp/constant"
library "$d/library/constant.ava" constant/units --contracts=on
cp "$d/library/client.ava" "$tmp/constant/"
"$ava" emit obj "$tmp/constant/client.ava" "$tmp/constant/client.o"
"$ava" link "$tmp/constant/client.o" "$tmp/constant/units.o" "$tmp/constant/demo"
execute "$tmp/constant/demo"
sed 's/100u32/99u32/' "$d/library/constant.ava" > "$tmp/edited.ava"
library "$tmp/edited.ava" changed --contracts=on
expect_error 'incompatible contract' "$ava" link "$tmp/constant/client.o" "$tmp/changed.o" "$tmp/mixed"
echo "Passed $count programs, contract diagnostics, failure paths and mixed links. Native execution = $native"
