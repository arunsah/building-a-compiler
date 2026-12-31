#!/bin/sh
set -eu
ava=$(cd "$(dirname "${AVA:-./ava}")" && pwd)/$(basename "${AVA:-./ava}")
src=examples/encoding
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
native=false
if [ "$(uname -sm)" = 'Linux x86_64' ]; then native=true; fi
run_native() {
    if "$native"; then
        chmod +x "$work/$1"
        status=0
        "$work/$1" || status=$?
        test "$status" = 42 || { echo "$1 exited with $status"; exit 1; }
    fi
}
for name in app attempt rollback sequence walk errors inline dot frames chunks capacities edits prefix tail signed span records two owner; do
    test "$("$ava" eval "$src/$name.ava")" = 42
    "$ava" build "$src/$name.ava" "$work/$name"
    run_native "$name"
done
sed 's/view\[0\] += 1/buf.clear(); view[0] += 1/' "$src/prefix.ava" >"$work/loan.ava"
if "$ava" check "$work/loan.ava" >"$work/log" 2>&1; then exit 1; fi
grep -F 'live borrow' "$work/log" >/dev/null
sed '/let x = r.read/i\
    buf.clear()
' "$src/owner.ava" >"$work/reader.ava"
if "$ava" check "$work/reader.ava" >"$work/log" 2>&1; then exit 1; fi
grep -F 'live borrow' "$work/log" >/dev/null
cat "$src/prefix.ava" >"$work/escape.ava"
echo 'fn escape(buf: &Buffer[u8]) -> &[?]u8 { buf.as_view() }' >>"$work/escape.ava"
"$ava" check "$work/escape.ava"
sed "s/let empty = buf.as_view()/let empty = escape(buf)/; s/if empty.len()/buf.clear(); if empty.len()/" "$work/escape.ava" >"$work/held.ava"
if "$ava" check "$work/held.ava" >"$work/log" 2>&1; then exit 1; fi
grep -F "live borrow" "$work/log" >/dev/null
echo "ok — byte streams, packed lists and codecs (native $native)"
