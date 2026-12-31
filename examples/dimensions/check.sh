#!/bin/sh
set -eu
ava=${AVA:-./ava}
src=examples/dimensions
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
test_case() {
    test "$("$ava" eval "$src/$1.ava")" = "$2"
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
test_case labels 42
test_case sizes_checked 42

# A named length and a direct length must enforce the same size bounds.
reject_size() {
    cat >"$work/error.ava" <<AVA
fn two() -> usize { 2 }
const TOP = 18446744073709551615usize
const COUNT = $1
fn main() -> i32 {
    let xs: [$2]u8 = 0
    xs.len() as i32
}
AVA
    reject 'size calculation overflows usize'
}
reject_size 'TOP + 2' COUNT
reject_size 'TOP + two()' COUNT
reject_size 'TOP + two()' 'TOP + two()'
reject_size 'two() - 3' COUNT
reject_size 'TOP * two()' COUNT
reject_size 'TOP << two()' COUNT
reject_size 'two() + TOP - 1' COUNT
reject_size 'TOP + two()' 'COUNT + two()'

sed 's/choose\[128\]/choose[0]/' "$src/width.ava" >"$work/error.ava"
reject 'compile-time error: host operation requires a running application'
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
