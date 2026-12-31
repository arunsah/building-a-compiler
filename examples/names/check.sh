#!/bin/sh
set -eu
ava=${AVA:-./ava}
case "$ava" in /*) ;; *) ava="$PWD/$ava" ;; esac
dir="$PWD/examples/names"
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
native=false
if [ "$(uname -s)-$(uname -m)" = Linux-x86_64 ]; then native=true; fi
bad() {
    want=$1; shift
    if "$@" >"$d/log" 2>&1 || ! grep -Fq "$want" "$d/log"; then
        echo "expected $want"; cat "$d/log"; exit 1
    fi
}
run() {
    code=0
    (cd "$d"; chmod +x "$1"; "./$1" >out 2>err) || code=$?
    if [ "$2" != "$code" ]; then
        echo "$1 exited $code, expected $2"; cat "$d/out" "$d/err"; exit 1
    fi
}
expect() {
    printf '%b' "$1" >"$d/expected"
    cmp "$d/expected" "$d/out"
    printf '%b' "$2" >"$d/expected"
    cmp "$d/expected" "$d/err"
}
for name in pool positions
do
    test "$("$ava" eval "$dir/$name.ava")" = 42
    "$ava" build "$dir/$name.ava" "$d/$name"
    if "$native"; then run "$name" 42; expect '' ''; fi
done
sed 's/    if saved !=/    let _ = pool.intern("blocked") catch _ { return -20 }; if saved !=/' "$dir/pool.ava" > "$d/stale.ava"
bad 'live borrow' "$ava" check "$d/stale.ava"
"$ava" build "$dir/repeat.ava" "$d/repeat"
sed 's/names.intern(key)/names.intern(word)/' "$dir/repeat.ava" > "$d/raw.ava"
"$ava" build "$d/raw.ava" "$d/raw"
sed 's/32768/8/' "$dir/repeat.ava" > "$d/tiny.ava"
"$ava" build "$d/tiny.ava" "$d/tiny"
cp "$dir/"*.names "$d/"
printf 'Δinput\ncaf\303\251\nजोड़\n' > "$d/original"
cmp "$d/original" "$d/left.names"
printf 'cafe\314\201\nजोड़\ncaf\303\251\n' > "$d/original"
cmp "$d/original" "$d/right.names"
if "$native"; then
    run repeat 0
    expect 'First repeat: café\n  first  left.names:2 (5 bytes)\n  again  right.names:1 (6 bytes)\nRead 6 names and found 3 distinct identifiers\n' ''
    run raw 0
    expect 'First repeat: café\n  first  left.names:2 (5 bytes)\n  again  right.names:3 (5 bytes)\nRead 6 names and found 5 distinct identifiers\n' ''
    run tiny 1
    expect '' 'Cannot read UTF-8 text from left.names\n'
    printf 'a\nb\n' > "$d/left.names"
    printf 'c\nd' > "$d/right.names"
    run repeat 0
    expect 'No repeated names\nRead 4 names and found 4 distinct identifiers\n' ''
    printf 'a\na\na\n' > "$d/left.names"
    run repeat 0
    expect 'First repeat: a\n  first  left.names:1 (1 bytes)\n  again  left.names:2 (1 bytes)\nRead 5 names and found 3 distinct identifiers\n' ''
    printf 'a\n\nb\n' > "$d/left.names"
    run repeat 1
    expect '' 'left.names:2: expected one identifier\n'
    printf '9bad\n' > "$d/left.names"
    run repeat 1
    expect '' 'left.names:1: expected one identifier\n'
fi

"$ava" build "$dir/tokens.ava" "$d/tokens"
"$ava" build "$dir/diagnostic.ava" "$d/diagnostic"
cp "$dir/fixtures/columns.ava" "$d/columns.ava"
bad '3:19: error:' "$ava" check "$d/columns.ava"
if "$native"; then
    for file in "$dir"/fixtures/*.ava; do
        cp "$file" "$d/input.ava"
        "$ava" show tokens "$d/input.ava" > "$d/bootstrap"
        run tokens 0
        cmp "$d/bootstrap" "$d/out"
        test ! -s "$d/err"
    done
    printf '%1023sΔinput\n' '' >"$d/input.ava"
    "$ava" show tokens "$d/input.ava" > "$d/bootstrap"
    run tokens 0
    cmp "$d/bootstrap" "$d/out"
    printf 'fn a() { 🚀 }\n' > "$d/input.ava"
    run tokens 6
    expect '' '1:10  unsupported bytes [9,13)\n'
fi
printf 'pub fn café(x: i32) -> i32 { x + 2 }\n' > "$d/math.ava"
printf 'import "./math.ava" { café }\nfn main() -> i32 { cafe\314\201(true) }\n' > "$d/input.ava"
bad "2:26: error: expected 'i32'" "$ava" check "$d/input.ava"
if "$native"; then
    run diagnostic 0
    expect '' 'input.ava:2:26: expected i32, found bool\nfn main() -> i32 { cafe\314\201(true) }\n                         ^\nmath.ava:1:8: declared here\npub fn café(x: i32) -> i32 { x + 2 }\n       ^\n'
fi
printf 'import "./missing.ava" { café }\nfn main() -> i32 { 1 }\n' >"$d/unresolved.ava"
bad '1:8: cannot resolve import ./missing.ava' "$ava" check "$d/unresolved.ava"
printf '// bad \303(\n' >"$d/invalid.ava"
bad '1:8: invalid UTF-8 at byte 7' "$ava" show tokens "$d/invalid.ava"

"$ava" build "$dir/malformed.ava" "$d/malformed"
if "$native"; then
    run malformed 0
    expect '' 'invalid.ava:1:8: invalid UTF-8 at byte 7\n// bad \134xC3(\n'
    printf 'ok\r\n\303\251\303(' >"$d/invalid.ava"
    run malformed 0
    expect '' 'invalid.ava:2:2: invalid UTF-8 at byte 6\n\134xC3\134xA9\134xC3(\n'
fi

# Save the first client. Each stage writes its own pair of output files.
library() {
    "$ava" emit obj "$1" "$2.o" --as-library --module demo.math
}
library "$dir/provider.ava" "$d/api"
grep -Fq 'pub fn जोड़(café: i32' "$d/api.ava"
cp "$dir/client.ava" "$d/client.ava"
"$ava" emit obj "$d/client.ava" "$d/client.o"
"$ava" link "$d/client.o" "$d/api.o" "$d/app"
mkdir "$d/next"
{
    printf 'fn private_before() -> i32 { 99 }\n'
    sed 's/जोड़/जोड़/;s/mark: str = "é"/mark: str = "x"/' "$dir/provider.ava"
} > "$d/updated.ava"
library "$d/updated.ava" "$d/next/api"
"$ava" link "$d/next/api.o" "$d/client.o" "$d/saved"
cp "$dir/client.ava" "$d/next/client.ava"
"$ava" emit obj "$d/next/client.ava" "$d/next/client.o"
"$ava" link "$d/next/client.o" "$d/next/api.o" "$d/fresh"
bad 'duplicate definition' "$ava" link "$d/api.o" "$d/next/api.o" "$d/client.o" "$d/duplicate"
printf 'pub fn जोड़(café: u32, mark: str = "é") -> i32 { 41 }\n' > "$d/changed.ava"
library "$d/changed.ava" "$d/other"
bad 'provided: fn demo.math.जोड़(u32' "$ava" link "$d/client.o" "$d/other.o" "$d/mismatch"
grep -Fq 'R_X86_64_PLT32' "$d/log"
printf 'pub fn other() -> i32 { 41 }\n' > "$d/changed.ava"
library "$d/changed.ava" "$d/renamed"
bad 'no ava_v1 definition' "$ava" link "$d/client.o" "$d/renamed.o" "$d/absent"
# Ava calls accept an equivalent identifier. C symbol names stay byte exact.
printf 'unsafe extern "c" fn cafe\314\201() -> i32\nfn main() -> i32 { unsafe { café() } }\n' >"$d/c.ava"
printf 'export "c" fn cafe\314\201() -> i32 { 42 }\n' >"$d/p.ava"
printf 'export "c" fn café() -> i32 { 42 }\n' >"$d/q.ava"
"$ava" emit obj "$d/c.ava" "$d/c.o"
"$ava" emit obj "$d/p.ava" "$d/p.o" --as-library
"$ava" emit obj "$d/q.ava" "$d/q.o" --as-library
"$ava" link "$d/c.o" "$d/p.o" "$d/foreign"
bad 'undefined symbol' "$ava" link "$d/c.o" "$d/q.o" "$d/different"
if "$native"; then
    run app 42
    run saved 42
    run fresh 43
    run foreign 42
fi
echo "ok — exact pool, repeat, lexical comparison, diagnostic and linkage (native $native)"
