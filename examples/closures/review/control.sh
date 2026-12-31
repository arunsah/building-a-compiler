#!/bin/sh
set -eu
ava=${1:-./ava}
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
reject() {
    r=0
    "$ava" check "$tmp/check.ava" > "$tmp/log" 2>&1 || r=$?
    test "$r" = 1 && grep -F "$1" "$tmp/log" || { cat "$tmp/log"; exit 1; }
}
for file in expression zero-input compare numeric wide promise; do
    result=$("$ava" eval "$here/$file.ava")
    printf '%s -> %s\n' "$file" "$result"
    test "$result" = 42
done
cp "$here/shared.inc" "$tmp/check.ava"
reject 'owner access conflicts with a live borrow'
cp "$here/loan-storage.inc" "$tmp/check.ava"
reject "does not satisfy 'Storable'"
sed 's/order.before(19)/order(19)/' "$here/compare.ava" > "$tmp/check.ava"
reject 'no callable operation matches these inputs'
cp "$here/numeric.ava" "$tmp/numeric.ava"
sed 's/f(40u8)/f(40)/' "$tmp/numeric.ava" > "$tmp/check.ava"
reject 'ambiguous callable inputs'
printf '%s\n' 'import "./numeric.ava" { Reader }' 'fn main() -> i32 { let r = Reader {}; r(44i32) }' > "$tmp/check.ava"
reject 'private callable operation'
"$ava" show asm "$here/wide.ava" --no-prelude > "$tmp/asm"
grep -F 'lea rdi, [rbp - 56]' "$tmp/asm"
grep -F 'lea r10, [rbp - 80]' "$tmp/asm"
