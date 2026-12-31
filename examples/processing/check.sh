#!/bin/sh
set -eu
ava=${AVA:-./ava}
src=examples/processing
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
native=false
if [ "$(uname -s)-$(uname -m)" = Linux-x86_64 ]; then native=true; fi
for name in query collisions patterns split nfc fields
do
    file="$src/$name.ava"
    answer=$("$ava" eval "$file")
    if [ "$answer" != 42 ]; then echo "$name gave $answer"; exit 1; fi
    "$ava" build "$file" "$work/$name"
    if "$native"; then
        chmod +x "$work/$name"
        code=0
        "$work/$name" || code=$?
        test "$code" = 42 || { echo "$name exited with $code"; exit 1; }
    fi
done
"$ava" test "$src/collisions.ava"
"$ava" test "$src/split.ava"
sed 's/    let value: i32/    table.clear(); let value: i32/' "$src/query.ava" > "$work/live.ava"
if "$ava" check "$work/live.ava" > "$work/log" 2>&1; then exit 1; fi
grep -q 'live borrow' "$work/log"
sed 's/    let (lo, hi)/    text.clear(); let (lo, hi)/' "$src/fields.ava" >"$work/no.ava"
if "$ava" check "$work/no.ava" > "$work/log" 2>&1; then exit 1; fi
grep -q 'live borrow' "$work/log"
"$ava" build "$src/corpus.ava" "$work/corpus"
if "$native" && [ -n "${CASES:-}" ]; then
    chmod +x "$work/corpus"
    "$work/corpus" < "$CASES"
fi
"$ava" build "$src/visits.ava" "$work/visits"
if "$native"; then
    chmod +x "$work/visits"
    "$work/visits" >"$work/out" 2>"$work/err"
    printf '...' > "$work/expected"
    test ! -s "$work/out"
    cmp "$work/expected" "$work/err"
fi
echo "ok — lookup, patterns, replacement and Unicode (native $native)"
