#!/bin/sh
set -eu
ava=${AVA:-./ava}
src=examples/dimensions
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
test_case() {
    test "$("$ava" run "$src/$1.ava")" = "$2"
    "$ava" build "$src/$1.ava" "$work/$1"
    if [ "$(uname -s)-$(uname -m)" = Linux-x86_64 ]; then
        chmod +x "$work/$1"
        status=0
        "$work/$1" || status=$?
        test "$status" = "$2"
    fi
}
reject() {
    if "$ava" check "$work/error.ava" >"$work/log" 2>&1; then exit 1; fi
    grep -F "$1" "$work/log" >/dev/null || { cat "$work/log"; exit 1; }
}
test_case direct 110
test_case named 110
test_case imported 128
test_case forward 0
test_case coordinate 42
test_case width 128
test_case capacity 72
sed 's/choose\[128\]/choose[0]/' "$src/width.ava" >"$work/error.ava"
reject 'requires native execution'
sed 's/\[10\]u8/[9]u8/' "$src/direct.ava" >"$work/error.ava"
reject '[10]u8'
cat >"$work/error.ava" <<'AVA'
const N = width()
fn width() -> usize { N }
fn take(a: [N]u8) -> usize { a.len() }
fn main() -> i32 { 0 }
AVA
reject 'cyclic calculation'
echo 'ok — ordinary calls in dimensions'
