#!/bin/sh
# Run from the companion root.
set -eu
ava=${AVA:-./ava}
dir=examples/numeric
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for path in "$dir"/*.ava; do
    name=$(basename "$path" .ava)
    "$ava" test "$path"
    result=$("$ava" eval "$path")
    if [ "$result" != 42 ]; then echo "$path returned $result" >&2; exit 1; fi
    "$ava" build "$path" "$tmp/$name"
    if [ "$(uname -sm)" = 'Linux x86_64' ]; then
        chmod +x "$tmp/$name"
        status=0
        "$tmp/$name" || status=$?
        if [ "$status" -ne 42 ]; then echo "$name exited with $status" >&2; exit 1; fi
        echo "ELF $name returned $status"
    fi
done
reject() {
    cp "$dir/rejected/$1.inc" "$tmp/bad.ava"
    status=0
    "$ava" "$2" "$tmp/bad.ava" >"$tmp/log" 2>&1 || status=$?
    if [ "$status" != 1 ] || ! grep -Fq "$3" "$tmp/log"; then
        cat "$tmp/log" >&2
        exit 1
    fi
    echo "Rejected $1 during $2"
}
reject live check "owner access conflicts with a live borrow"
reject alias check "cannot take exclusive access"
reject outside run "precondition failed"
reject escape check "cannot return a local view descriptor"
