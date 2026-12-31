#!/bin/sh
# Run at the companion root. AVA can select a separate compiler build.
set -eu
ava=${AVA:-./ava}
dir=examples/text
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

expect() {
    wanted=$1
    shift
    actual=$("$@")
    if [ "$actual" != "$wanted" ]; then
        printf '%s returned %s, expected %s\n' "$*" "$actual" "$wanted" >&2
        exit 1
    fi
}

reject() {
    wanted=$1
    shift
    status=0
    "$@" > "$work/log" 2>&1 || status=$?
    if [ "$status" -ne 1 ] || ! grep -Fq "$wanted" "$work/log"; then
        printf 'expected %s from %s\n' "$wanted" "$*" >&2
        cat "$work/log" >&2
        exit 1
    fi
}

# Keep the spellings exact even in editors that normalise pasted source.
probe="$work/input.ava"
expect 169 "$ava" eval "$dir/bytes.ava"
expect 42 "$ava" eval "$dir/names.ava"
printf 'fn main() -> i32 {\n    let caf\303\251 = 1\n    let cafe\314\201 = 2\n    0\n}\n' > "$probe"
reject '3:9: error:' "$ava" check "$probe"
grep -Fq '2:9: note:' "$work/log"
printf 'fn main() -> i32 {\r\n    let café = 1\r    return café + missing\n}\n' > "$probe"
reject '3:19: error:' "$ava" check "$probe"
for bytes in '\200' '\300\200' '\303(' '\340\237\277' '\355\240\200' '\360\217\200\200' '\364\220\200\200' '\365\200\200\200' '\342\202'; do
    printf '// bad %b' "$bytes" > "$probe"
    reject '1:8: invalid UTF-8 at byte 7' "$ava" show tokens "$probe"
done
printf '\357\273\277fn main() -> i32 { 42 }\n' > "$probe"
reject 'unexpected UTF-8 BOM' "$ava" check "$probe"
printf 'fn main() -> i32 { let \314\201a = 42; 42 }\n' > "$probe"
reject 'cannot start an identifier' "$ava" check "$probe"
printf '1..4 10.max(32) 18446744073709551616\n' > "$probe"
"$ava" show tokens "$probe" > "$work/tokens"
grep -Fq '1:2  symbol  ..' "$work/tokens"
grep -Fq '1:8  symbol  .' "$work/tokens"
grep -Fq 'integer  18446744073709551616' "$work/tokens"

# The compiler can link a provider and consumer on both hosts.
printf 'pub fn cafe\314\201(x: i32) -> i32 { x + 2 }\n' > "$work/provider.ava"
"$ava" emit obj --as-library --module demo.math "$work/provider.ava" "$work/api.o"
grep -Fq 'pub fn café(' "$work/api.ava"
printf 'import "./api.ava" { café }\nfn main() -> i32 { cafe\314\201(40) }\n' > "$probe"
"$ava" build "$probe" "$work/api.o" "$work/linked"
if [ "$(uname -s)-$(uname -m)" = Linux-x86_64 ]; then
    chmod +x "$work/linked"
    status=0
    "$work/linked" || status=$?
    test "$status" = 42
fi
"$ava" show config --enable café --enable "$(printf 'cafe\314\201')" > "$work/config"
grep -Eq '^build options +café$' "$work/config"

cp "$dir/delimiters.inc" "$probe"
"$ava" show ast "$probe" > "$work/ast"
test "$(grep -c '^[ ]*template$' "$work/ast")" -eq 2
printf 'test "a } and { remain label bytes" {}\n' > "$probe"
"$ava" test "$probe" --list > "$work/cases"
grep -Fq 'a } and { remain label bytes' "$work/cases"
printf '    ````next\n```\n' > "$probe"
reject '1:5: unterminated fenced comment' "$ava" show tokens "$probe"
printf '  ```info\n\303(' > "$probe"
reject '2:1: invalid UTF-8' "$ava" check "$probe"
printf '""""""\n' > "$probe"
reject 'unterminated string' "$ava" show tokens "$probe"
for invalid in '"x }"' '"\q"' '"\u{d800}"' '"\u{110000}"' '"\u{}"' '"\u{0000001}"'; do
    printf '%s\n' "$invalid" > "$probe"
    reject '1:' "$ava" show tokens "$probe"
done
printf 'fn main() -> i32 { let x = "{1, 2}"\n 42 }\n' > "$probe"
reject "expected '}' after template expression" "$ava" show syntax "$probe"
echo 'ok — source bytes, names, interfaces, fields and fences'

native=false
if [ "$(uname -s)-$(uname -m)" = Linux-x86_64 ]; then native=true; fi
run_target() {
    if "$native"; then
        chmod +x "$1"
        status=0
        "$1" > "$work/out" 2> "$work/err" || status=$?
        if [ "$status" -ne "$2" ]; then
            echo "$1 exited with $status, expected $2" >&2
            cat "$work/err" >&2
            exit 1
        fi
    fi
}
for name in characters literals scalars report; do
    path="$dir/$name.ava"
    "$ava" test "$path"
    expect 42 "$ava" eval "$path"
    "$ava" build "$path" "$work/$name"
    run_target "$work/$name" 42
done
case_number=0
for bad in '55296' '57343' '1114112' '(-1i8)' '(4294967296u64 + 65u64)'; do
    case_number=$((case_number + 1))
    printf 'fn main() -> i32 { const c = %s as char\n c as i32 }\n' "$bad" > "$probe"
    reject 'compile-time error: invalid Unicode scalar' "$ava" check "$probe"
    printf 'fn main() -> i32 { let c = %s as char\n c as i32 }\n' "$bad" > "$probe"
    reject 'runtime error: invalid Unicode scalar' "$ava" run "$probe"
    "$ava" build "$probe" "$work/invalid-$case_number"
    if "$native"; then
        chmod +x "$work/invalid-$case_number"
        if "$work/invalid-$case_number" 2> "$work/err"; then exit 1; fi
        grep -Fq 'runtime error: invalid Unicode scalar' "$work/err"
    fi
done
printf "%s\n" "fn main() -> i32 { ('a' + 'b') as i32 }" > "$probe"
reject 'requires integer operands' "$ava" check "$probe"
printf '%s\n' 'fn main() -> i32 { "abc"[0] as i32 }' > "$probe"
reject 'select a byte' "$ava" check "$probe"
printf '%s\n' 'fn leak(s: str) -> StaticStr { s }' 'fn main() -> i32 { 1 }' > "$probe"
reject "expected 'StaticStr'" "$ava" check "$probe"
printf '%s\n' 'fn leak(s: str) -> &[?]u8 { s.as_bytes() }' 'fn main() -> i32 { 1 }' > "$probe"
# Lesson 47 copies a shared result descriptor into the caller.
"$ava" check "$probe"
printf '%s\n' 'import "std/collections" { ArrayList }' 'fn bad(x: ArrayList[str]) -> void {}' 'fn main() -> i32 { 1 }' > "$probe"
reject 'Storable' "$ava" check "$probe"

# The caller builds the default while the provider supplies a second copy.
printf '%s\n' 'pub fn name(value: str = "A\0B") -> bool { value == "A\0B" }' > "$work/text.ava"
"$ava" emit obj --as-library --module demo.text "$work/text.ava" "$work/message.o"
grep -Fq '"A\u{0}B"' "$work/message.ava"
printf '%s\n' 'import "./message.ava" { name }' 'fn main() -> i32 { if name() { 42 } else { 1 } }' > "$probe"
"$ava" build "$probe" "$work/message.o" "$work/client"
run_target "$work/client" 42
echo 'ok — scalar checks, static addresses, Unicode slices and all eight splits'
