#!/bin/sh
# Acceptance checks. Never run a reset fixture.
set -eu
ava=${1:-./ava}
here=$(cd "$(dirname "$0")" && pwd)
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
failures=0
expect() {
    label=$1
    wanted=$2
    reason=$3
    shift 3
    got=0
    "$ava" "$@" >"$d/log" 2>&1 || got=$?
    if test "$wanted" != "$got" || { test -n "$reason" && ! grep -Fq "$reason" "$d/log"; }; then
        failures=$((failures+1))
        echo "OPEN $label (wanted $wanted, got $got)"
    else
        echo "PASS $label"
    fi
    cat "$d/log"
}
# Isolate each origin. Use only the checker on these inputs.
cp "$here/providers.inc" "$d/kept.ava"
sed '/boxes.reset()/d' "$d/kept.ava" >"$d/live.ava"
sed 's/boxes.reset()/actions.reset()/' "$d/kept.ava" >"$d/action.ava"
sed '/var item =/d;s/item.call(20)/f(20)/' "$d/kept.ava" >"$d/plain.ava"
msg='invalidate a live allocation'
expect 'both providers live' 0 '' check "$d/live.ava"
expect 'concrete captured box' 1 "$msg" check "$d/plain.ava"
expect 'storage provider' 1 "$msg" check "$d/action.ava"
expect 'resident provider' 1 "$msg" check "$d/kept.ava"
sed -e 's/Allocator, Arena/Allocator, Resettable, Arena/' -e '/^fn retry/,$d' examples/closures/registry.ava >"$d/registry.ava"
sed -e '1d' -e 's/var source = ReservationSource.capture(actions)/var list = Registry.init() with (allocator = actions)/' \
    -e 's/var item = AllocatedAction.try_keep.*/list.add(f)?/' -e 's/item.call(20)/list.send(20)/' "$d/kept.ava" >>"$d/registry.ava"
sed '/boxes.reset()/d' "$d/registry.ava" > "$d/registered.ava"
expect 'registered with both providers live' 0 '' check "$d/registered.ava"
expect 'registered resident provider' 1 "$msg" check "$d/registry.ava"
# Compare two spellings of one pure arithmetic call.
cp "$here/indexed.inc" "$d/indexed.ava"
sed 's/scale(p/scale.times(p/' "$d/indexed.ava" >"$d/named.ava"
expect 'named method' 0 42 eval "$d/named.ava"
expect 'callable with indexed argument' 0 42 eval "$d/indexed.ava"
# Compare a source import with its generated interface.
cp "$here/factories.ava" "$d/original.ava"
cp "$here/client.inc" "$d/use.ava"
cp "$here/invoke.inc" "$d/entry.ava"
expect 'source invocation' 0 42 eval "$d/use.ava"
expect 'source hides invoke' 1 "unknown field 'invoke'" check "$d/entry.ava"
mkdir "$d/build"
sed -n '1p;2h;3{p;g;p;}' "$d/original.ava" >"$d/reordered.ava"
for src in original reordered; do
    "$ava" emit obj "$d/$src.ava" "$d/build/$src.o" --as-library --module acme.names
    grep 'struct AvaClosure_' "$d/build/$src.ava"
done
cp "$d/use.ava" "$d/entry.ava" "$d/build/"
expect 'interface hides invoke' 1 "unknown field 'invoke'" check "$d/build/entry.ava"
# A second interface must preserve the operation-only entry on re-export.
printf '%s\n' 'pub import "./original.ava" { first as make }' 'pub fn version() -> i32 { 1 }' >"$d/build/export.ava"
"$ava" emit obj "$d/build/export.ava" "$d/build/facade.o" --as-library --module acme.facade
sed 's/original.ava/facade.ava/;s/first/make/g' "$d/entry.ava" >"$d/build/indirect.ava"
expect 're-export hides invoke' 1 "unknown field 'invoke'" check "$d/build/indirect.ava"
sed 's/one.invoke/one/' "$d/build/indirect.ava" >"$d/build/allowed.ava"
expect 're-export supports invocation' 0 '' check "$d/build/allowed.ava"
"$ava" emit obj "$d/build/use.ava" "$d/use.o"
expect 'original link' 0 '' link "$d/use.o" "$d/build/original.o" "$d/old"
expect 'reordered link' 0 '' link "$d/use.o" "$d/build/reordered.o" "$d/new"
# On refusal the returned closure retains only its original provider.
cp "$here/refusal.inc" "$d/refusal.ava"
expect 'refusal releases the reservation source' 0 '' check "$d/refusal.ava"
sed 's/actions.reset()/boxes.reset()/' "$d/refusal.ava" >"$d/reject.ava"
expect 'refusal preserves the capture' 1 "$msg" check "$d/reject.ava"
expect 'one index evaluation' 0 42 eval "$here/evaluate.ava"
sed 's/let n: i32 = 44/let n = [44i32]/;s/f(n)/f(n[0])/' "$here/numeric.ava" >"$d/overload.ava"
expect 'indexed overload' 0 42 eval "$d/overload.ava"
# A real public method called invoke must still work through either spelling.
"$ava" emit obj "$here/named.ava" "$d/build/named.o" --as-library --module acme.named
cp "$here/named-client.inc" "$d/build/named-client.ava"
"$ava" emit obj "$d/build/named-client.ava" "$d/named-client.o"
expect 'public invoke' 0 '' link "$d/named-client.o" "$d/build/named.o" "$d/public"
for src in original reordered; do
    grep -Fq 'struct AvaClosure_v1_1_result_first {' "$d/build/$src.ava"
done
if test "$(uname -s)-$(uname -m)" = Linux-x86_64; then
    for app in old new public; do
        chmod +x "$d/$app"
        status=0
        "$d/$app" || status=$?
        echo "$app -> $status"
        test "$status" = 42
    done
fi
echo "$failures unmet checks"
test "$failures" = 0
