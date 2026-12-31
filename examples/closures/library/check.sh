#!/bin/sh
# From the checkout root, supply the compiler and a fresh directory for Linux programs.
set -eu
ava=$1
out=$2
mkdir -p "$out"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
s=examples/closures/sensors
d=examples/closures/library
reject() {
    reason=$1
    shift
    r=0
    "$@" >"$tmp/log" 2>&1 || r=$?
    test "$r" = 1 && grep -F "$reason" "$tmp/log" || { cat "$tmp/log"; exit 1; }
}
provider() {
    "$ava" emit obj "$1" "$tmp/$2.o" --as-library --module "acme.$3"
}
client() {
    cp "$1" "$tmp/$2.ava"
    "$ava" emit obj "$tmp/$2.ava" "$tmp/$2.o"
    "$ava" link "$tmp/$2.o" "$tmp/$3.o" "$out/$2"
    chmod +x "$out/$2"
}
provider "$s/rules.ava" rules rules
grep -F 'format=12' "$tmp/rules.ava"
grep -F 'slot1: bool' "$tmp/rules.ava"
client "$s/main.ava" main rules
cp "$s/alias.inc" "$tmp/forward.ava"
provider "$tmp/forward.ava" alias facade
client "$s/saved.inc" saved rules
sed 's/if saved.test(10) and not saved.test(12)/if saved.test.slot0 == 9/' "$tmp/saved.ava" >"$tmp/bad.ava"
reject "private field 'slot0'" "$ava" check "$tmp/bad.ava"
sed 's/was_high/previous/g' "$s/rules.ava" >"$tmp/rename.ava"
printf 'fn unrelated() { fn(x: i32) { x } }\n' >"$tmp/extra.ava"
cat "$tmp/rename.ava" >>"$tmp/extra.ava"
provider "$tmp/extra.ava" renamed rules
cmp "$tmp/rules.ava" "$tmp/renamed.ava"
"$ava" link "$tmp/main.o" "$tmp/renamed.o" "$out/renamed"
chmod +x "$out/renamed"
sed 's/var was_high = false/var was_high = 0/; s/and not was_high/and was_high == 0/; s/was_high = high/was_high = if high { 1 } else { 0 }/' "$s/rules.ava" >"$tmp/layout.ava"
provider "$tmp/layout.ava" changed rules
reject 'crossing' "$ava" link "$tmp/main.o" "$tmp/changed.o" "$tmp/rejected"
sed 's/rules.ava/changed.ava/' "$s/main.ava" >"$tmp/new.inc"
client "$tmp/new.inc" new changed
cp "$s/probe.ava" "$tmp/probe.ava"
reject 'external' "$ava" check "$tmp/probe.ava"

provider "$d/loan.ava" loan loan
client "$d/borrow.ava" borrow loan
sed '/var x = saved(n)/a\
    n = 12
' "$tmp/borrow.ava" >"$tmp/bad.ava"
reject 'owner access conflicts with a live borrow' "$ava" check "$tmp/bad.ava"
provider "$d/ticket.ava" ticket ticket
client "$d/destroy.ava" destroy ticket

# A source wrapper accepts predicates unknown to the compiled engine.
provider "$d/engine.ava" engine engine
cp "$d/scores.ava" "$tmp/scores.ava"
client "$d/client.ava" client engine
sed 's/check.call(40)/check.call(41)/' "$d/engine.ava" >"$tmp/other.ava"
provider "$tmp/other.ava" replaced engine
cmp "$tmp/engine.ava" "$tmp/replaced.ava"
"$ava" link "$tmp/client.o" "$tmp/replaced.o" "$out/replaced"
chmod +x "$out/replaced"

# Same method name, same input and result types, different implementations.
provider "$d/methods.ava" methods methods
test "$(grep -c 'struct AvaClosure_' "$tmp/methods.ava")" = 2
test "$("$ava" eval "$d/compose.ava")" = 42
client "$d/compose.ava" compose methods
