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
expect 169 "$ava" run "$dir/bytes.ava"
expect 42 "$ava" run "$dir/names.ava"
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
