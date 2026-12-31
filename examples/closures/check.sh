#!/bin/sh
# From the checkout root, supply the compiler pathname as the first argument.
set -eu
ava=${1:-./ava}
dir=examples/closures
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for src in "$dir"/*.ava; do
    actual=$("$ava" eval "$src")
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

sed 's/m\[0, 1\] = 90/m[1, 1] = 90/' "$dir/loan.ava" >"$tmp/probe.ava"
reject check 'owner access conflicts with a live borrow'
sed '/let received/a\
    let again = deliver()
' "$dir/once.ava" >"$tmp/probe.ava"
reject check "value 'deliver' is used after being moved"
sed 's/CallMut/CallOnce/' "$dir/twice.ava" >"$tmp/probe.ava"
reject check "value 'f' is used after being moved"
sed 's/CallMut/Call/' "$dir/twice.ava" >"$tmp/probe.ava"
reject check 'does not satisfy the callable requirement'
sed 's/@call fn matrix/@call fn duplicate(self: \&Self, x: f32) -> bool { true }\
    @call fn matrix/' "$dir/activate.ava" >"$tmp/probe.ava"
reject check 'overlapping callable inputs'
sed 's/trait Call/trait LocalCall/;s/impl Call/impl LocalCall/;s/F: Call/F: LocalCall/' "$dir/scale.ava" >"$tmp/body"
{ echo 'trait LocalCall[I, O] { fn call(self: &Self, value: I) -> O }'; cat "$tmp/body"; } >"$tmp/probe.ava"
reject check 'cannot call a value'

"$ava" test "$dir/scores.ava"
for src in "$dir"/sensors/main.ava "$dir"/sensors/probe.ava; do
    test "$("$ava" eval "$src")" = 42
done
"$ava" show ir "$dir/sensors/probe.ava" >"$tmp/ir"
test "$(grep -c '^fn ' "$tmp/ir")" = 1
grep -F 'const.i32 42' "$tmp/ir"
sed '/var x = saved(n)/a\
    n = 12
' "$dir/borrowed.ava" >"$tmp/probe.ava"
reject check 'owner access conflicts with a live borrow'
bad_result() {
    printf '%s\nfn main() -> i32 { 42 }\n' "$1" >"$tmp/probe.ava"
    reject check "$2"
}
bad_result 'fn f() { f() }' 'recursive inference needs an explicit result type'
bad_result 'fn f(x: i32) { if x == 0 { return 7 }; false }' 'cannot supply this result'
bad_result 'fn f(var x: i32) -> Call() -> i32 { fn() { x += 1; x } }' 'does not satisfy this callable promise'
bad_result 'fn f() { var g = 10; let n = &mut g; fn() { n += 1; n } }' 'cannot return a loan of local storage'

sed 's/twice.value() \* x/drop(twice); x/' "$dir/registry.ava" >"$tmp/probe.ava"
reject check 'does not satisfy the callable requirement'
sed '1s/Allocator,/Allocator, Resettable,/; /var moved = first/a\
    arena.reset()
' "$dir/registry.ava" >"$tmp/probe.ava"
reject check 'invalidate a live allocation'
sed 's/First(first)/First(second)/' "$dir/either.ava" >"$tmp/probe.ava"
reject check 'expected'
sed 's/add(21)/fn(x: i32) { x + 21 }/' "$dir/handlers.ava" >"$tmp/probe.ava"
reject check 'as the type argument'

"$ava" show asm "$dir/matrix.ava" --no-prelude >"$tmp/asm"
test "$(grep -c 'rep movsb' "$tmp/asm")" = 1
grep -F 'sub rsp, 524384' "$tmp/asm"
"$ava" show asm "$dir/table.ava" >"$tmp/asm"
grep -F 'lea rax, [rip + .Larray_' "$tmp/asm"
sed 's/seed + (i \* 128 + j) as i32/if i == 0 and j == 19 { 20 } else { 0 }/' "$dir/table.ava" >"$tmp/probe.ava"
"$ava" show asm "$tmp/probe.ava" >"$tmp/asm"
if grep -q 'Larray_' "$tmp/asm"; then exit 1; fi
sed 's/let b = read/const b = read/' "$dir/table.ava" >"$tmp/probe.ava"
"$ava" show ir "$tmp/probe.ava" >"$tmp/ir"
if grep -q '65536 bytes' "$tmp/ir"; then exit 1; fi

bad_result 'fn f() { let op: Call(i32) -> i32 = fn(x) { x }; op(42) }' 'use a callable requirement'
bad_result 'fn f(flag: bool) { let n = 2; if flag { fn() { n } } else { fn() { n + 1 } } }' 'as the function result'
"$ava" show asm "$dir/pressure.ava" --no-prelude >"$tmp/asm"
grep -F '[rbp + 16]' "$tmp/asm"
grep -F '[rsp]' "$tmp/asm"
grep -F 'lea r10' "$tmp/asm"
test "$("$ava" eval "$dir/library/client.ava")" = 42
sh "$dir/sensors/check.sh" "$ava"
sh "$dir/review/control.sh" "$ava"
sh "$dir/review/review.sh" "$ava"
