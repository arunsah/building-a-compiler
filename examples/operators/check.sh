#!/bin/sh
# Run from the companion root. This checks the traits and their operator clients.
set -eu
ava=${AVA:-./ava}
d=examples/operators
t=examples/traits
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
for f in "$t"/*.ava "$d"/*.ava "$d"/geometry/main.ava "$d"/library/main.ava examples/text/names.ava examples/pointers/raw/indirect.ava; do
    count=$((count + 1))
    result=$("$ava" eval "$f")
    printf '%s -> %s\n' "$f" "$result"
    test "$result" = 42
    "$ava" build "$f" "$tmp/app-$count"
    execute "$tmp/app-$count"
done

reject() {
    status=0
    "$ava" check "$1" > "$tmp/error" 2>&1 || status=$?
    test "$status" = 1 && grep -Fq "$2" "$tmp/error" || { cat "$tmp/error" >&2; exit 1; }
    printf 'rejected %s\n' "$1"
}
reject "$t/errors/ambiguous.ava" 'ambiguous associated type'
reject "$t/errors/qualified.ava" 'bound does not establish'
sed 's/Out = bool/Out = i32/; s/{ 42 }/{ choose(42) }/' "$t/errors/qualified.ava" > "$tmp/qualified.ava"
test "$("$ava" eval "$tmp/qualified.ava")" = 42
reject "$t/errors/missing.ava" 'missing associated type'
reject "$t/errors/cycle.ava" 'cyclic or too deeply nested'
reject "$t/errors/conflict.ava" 'duplicate implementation'
reject "$t/errors/change.ava" 'does not satisfy'
reject "$t/errors/default.ava" 'no bound provides method'
reject "$d/errors/primitive.ava" 'cannot replace a built-in'
reject "$d/errors/update.ava" 'as the compound result'
reject "$d/errors/ambiguous.ava" 'ambiguous operator'
reject "$d/errors/borrow.ava" 'reserved prefix'
reject "$d/errors/group.ava" 'conflicting operator grouping'
reject "$d/errors/hidden.ava" 'not in scope'
reject "$d/errors/no-impl.ava" 'no matching implementation'
reject "$d/errors/unknown.ava" "unknown operator '⊕⊕+'"
reject "$d/errors/written.ava" 'without escapes'
"$ava" show ir "$d/geometry/main.ava" > "$tmp/ir"
test "$(grep -c 'call.i32 .*point_sum' "$tmp/ir")" = 2
"$ava" emit obj "$d/library/units.ava" "$tmp/units.o" --as-library --module acme.units
cp "$d/library/main.ava" "$tmp/main.ava"
"$ava" emit obj "$tmp/main.ava" "$tmp/main.o"
"$ava" link "$tmp/main.o" "$tmp/units.o" "$tmp/client"
execute "$tmp/client"
echo "Passed traits, operators and the library boundary. Native execution = $native"
