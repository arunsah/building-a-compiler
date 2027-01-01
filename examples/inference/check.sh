#!/bin/sh
# Run from the repository root.
set -eu
ava=${AVA:-./ava}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cat > "$tmp/expected" <<'OUT'
16 i32 Range[usize]
0 Range[i32]
[2, 3]u8 bool i32
u8 0
251 7 1
255 2 4
0 0
0 0
255 255
0 0
90 -9 -9 true true
OUT
"$ava" run examples/inference/values.ava > "$tmp/actual"
diff -u "$tmp/expected" "$tmp/actual"
"$ava" build examples/inference/values.ava -o "$tmp/values"
if test "$(uname -sm)" = "Linux x86_64"; then
    "$tmp/values" > "$tmp/native"
    diff -u "$tmp/expected" "$tmp/native"
fi
# Naming a move-only value leaves it available. A discarded Err drops it once.
printf 'Ticket\ndrop 1\n42\n' > "$tmp/discard.expected"
"$ava" run examples/inference/discard.ava > "$tmp/actual"
diff -u "$tmp/discard.expected" "$tmp/actual"
"$ava" build examples/inference/discard.ava -o "$tmp/discard"
if test "$(uname -sm)" = "Linux x86_64"; then
    "$tmp/discard" > "$tmp/native"
    diff -u "$tmp/discard.expected" "$tmp/native"
fi
reject() {
    printf 'fn test(x: i32) {\n%b\n}\nfn main() { test(0) }\n' "$1" > "$tmp/no.ava"
    if "$ava" check "$tmp/no.ava" 2>"$tmp/err"; then cat "$tmp/no.ava"; exit 1; fi
    grep -F "$2" "$tmp/err" >/dev/null || { cat "$tmp/err"; exit 1; }
}
reject 'for n in 0..=256 { let b: u8 = n }' "expected 'u8'"
reject 'for n in -1i32..3 { let b: u8 = n }' "expected 'u8'"
# Even identical positive values do not decide between incompatible widths.
reject 'let a: u8 = 10; let b: i8 = 10; let v = [a,b]' "expected 'u8'"
reject 'let a: u8 = 10; let b: i8 = 10; let v = [b,a]' "expected 'i8'"
reject 'let a: u8 = 10; let b: i8 = 10; let v = if true { a } else { b }' "expected 'u8'"
reject 'let a: u8 = 10; let b: i32 = 300; let v: [2]u8 = [a,b]' "expected 'u8'"
reject 'let b: u8 = -1' 'negative literal'
reject 'let b: u128 = -1' 'negative literal'
reject 'let b: u64 = x' "expected 'u64'"
reject 'let b = x + 1u32' 'different types'
reject 'if x >= 0 or x <= 255 { let b: u8 = x }' "expected 'u8'"
reject 'if x >= 0 and x <= 255 { let b: u8 = x }\nlet b: u8 = x' "expected 'u8'"
reject 'var y = x\nif y >= 0 and y <= 255 { y = 300; let b: u8 = y }' "expected 'u8'"
reject 'let n = 42 ?? 0' 'Option or Result'
reject 'let s = type_name()' 'type_name(value)'
reject 'let s = type_name(missing)' 'missing'
echo "integer proofs, fallback and type names passed"
