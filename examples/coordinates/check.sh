#!/bin/sh
# Run in the companion root. The optional proof uses the Lesson 46 driver.
set -eu
ava=${AVA:-./ava}
d=examples/coordinates
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
for pair in loop:42 edges:42 compare:42 filter:43; do
    program=${pair%:*}
    expected=${pair#*:}
    test "$("$ava" eval "$d/$program.ava")" = "$expected"
    "$ava" build "$d/$program.ava" "$t/$program"
    if test "$(uname -sm)" = 'Linux x86_64'; then
        chmod +x "$t/$program"
        rc=0
        "$t/$program" || rc=$?
        test "$rc" = "$expected"
    fi
done
"$ava" test "$d/filter.ava"
reject() {
    printf 'fn main() -> i32 {\n%b\n}\n' "$1" > "$t/no.ava"
    if "$ava" check "$t/no.ava" 2>"$t/err"; then cat "$t/no.ava"; exit 1; fi
    grep -F "$2" "$t/err"
}
reject 'let xs = [42]\nlet i: i32 = 0\nxs[i]' 'as an array index'
reject 'let xs = [42]\nvar i = 0\ni += 1\nxs[i]' 'as an array index'
reject 'var i = 255\ni += 1\nlet n: u8 = i\nn as i32' 'as the initialiser'
reject 'let x = 250u8\nlet n: u16 = x + 10\nn as i32' 'as the initialiser'
reject 'let x = -129\nlet n: i8 = x\nn as i32' 'out of range'
reject 'let xs = [42]\nlet i = [0i32]\nxs.get(i) ?? 0' 'expected [K]usize'
printf '%s\n' 'fn main() -> i32 { if -1 == 255u8 and 255u8 == -1 { return 42 }; 0 }' > "$t/warn.ava"
test "$("$ava" eval "$t/warn.ava" 2>"$t/warnings")" = 42
test "$(grep -c 'unsigned negation' "$t/warnings")" -eq 2
printf '%s\n' 'fn main() -> i32 { let xs = [[40,42],[3,4]]; let i = 0u8; let v = &xs[i, ..]; v[1] }' > "$t/row.ava"
test "$("$ava" eval "$t/row.ava")" = 42
printf '%s\n' 'fn choose[T](p: (i32, i32), other: T) -> i32 { p.0 }' 'fn main() -> i32 { let x = 42u8; choose((x, 1), 1) }' > "$t/tuple.ava"
if "$ava" check "$t/tuple.ava" 2>"$t/tuple.error"; then exit 1; fi
grep -F "u8" "$t/tuple.error"
echo 'integer contexts and image boundaries passed'
