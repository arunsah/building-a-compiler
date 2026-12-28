#!/bin/sh
# From the checkout root, supply the compiler pathname as the first argument.
set -eu
ava=${1:-./ava}
dir=examples/closures
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for src in "$dir"/*.ava; do
    actual=$("$ava" run "$src")
    printf '%s -> %s\n' "$src" "$actual"
    test "$actual" = 42
done

reject() {
    status=0
    "$ava" "$1" "$tmp/probe.ava" >"$tmp/log" 2>&1 || status=$?
    test "$status" = 1 && grep -F "$2" "$tmp/log" || { cat "$tmp/log"; exit 1; }
}

sed 's/probe(3, false)/probe(3, true)/' "$dir/lazy.ava" >"$tmp/probe.ava"
reject run 'index 3 out of bounds for length 3'
sed 's/if keep(19)/if keep.limit == 18/' "$dir/job.ava" >"$tmp/probe.ava"
reject check "unknown field 'limit'"
sed 's/var update/let update/' "$dir/row.ava" >"$tmp/probe.ava"
reject check 'receiver requires write access'
sed 's/let passes =/let passes: fn(i32) -> bool =/' "$dir/saved.ava" >"$tmp/probe.ava"
reject check 'fn(i32) -> bool'
"$ava" show ir "$dir/row.ava" --no-prelude > "$tmp/ir"
test "$(grep -c 'check_index' "$tmp/ir")" = 1
grep -F 'load.[3]i32 local.0[1]' "$tmp/ir"
"$ava" show ir "$dir/visits.ava" --no-prelude > "$tmp/ir"
test "$(grep -c '^fn ' "$tmp/ir")" = 1
