#!/bin/sh
set -eu
ava=${AVA:-./ava}
dir=examples/console
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
native=false
if [ "$(uname -sm)" = "Linux x86_64" ]; then native=true; fi

sample() {
    name=$1
    printf '%b' "$2" > "$d/in"
    printf '%b' "$3" > "$d/want"
    for command in run native; do
        code=0
        if [ "$command" = native ]; then
            "$ava" build "$dir/$name.ava" "$d/$name-$5"
            if ! "$native"; then continue; fi
            chmod +x "$d/$name-$5"
            "$d/$name-$5" <"$d/in" >"$d/out" 2>"$d/err" || code=$?
        else
            "$ava" run "$dir/$name.ava" <"$d/in" >"$d/out" 2>"$d/err" || code=$?
        fi
        if [ "$code" != "$4" ] || [ -s "$d/err" ]; then cat "$d/err"; exit 1; fi
        cmp "$d/out" "$d/want"
    done
}
sample hello '' 'Hello, World!\n' 0 greeting
sample double '21\n' '42\n' 0 number
sample double '2x\n' '' 1 malformed
sample double '' '' 1 eof
sample lines '2 café\r\n' '2 café\n' 0 token
sample lines '2 \303\n' '' 2 incomplete
sample window '42' '42' 0 short
printf '1 2 3\n3\n' >"$d/want"
"$ava" eval examples/formatting/order.ava --profile "$d/order" >"$d/out"
cmp "$d/out" "$d/want"
grep -q '^result 3$' "$d/order"
# A guest-requested exit has no return value or completed profile.
for command in run eval; do
    status=0
    "$ava" "$command" "$dir/hello.ava" --profile "$d/fail" >&- 2>"$d/err" || status=$?
    test "$status" = 1 && test ! -e "$d/fail" && test ! -s "$d/err" || exit 1
done
cat > "$d/const.ava" <<'AVA'
import "std/io"
fn write() -> i32 { io.println("unexpected"); 42 }
fn main() { const n = write(); n }
AVA
if "$ava" check "$d/const.ava" >"$d/out" 2>"$d/err"; then exit 1; fi
test ! -s "$d/out"
grep -q 'compile-time error: host operation' "$d/err"
cat > "$d/local.ava" <<'AVA'
fn read_once() -> i32 { 42 }
fn main() { read_once() }
AVA
test "$("$ava" eval "$d/local.ava")" = 42
cp -R lib "$d/lib"
sed 's/fn read_once(fd: i32, buffer: \&mut /fn read_once(fd: i32, buffer: \& /' lib/std/io/handle.ava > "$d/lib/std/io/handle.ava"
if "$ava" check "$dir/double.ava" --lib-root "$d/lib" >"$d/out" 2>"$d/err"; then exit 1; fi
grep -q 'invalid interpreter service declaration' "$d/err"
cc -std=c17 -pedantic -Wall -Wextra -Werror "$dir/services.c" -o "$d/services"
"$d/services" 2>"$d/log" || { cat "$d/log"; exit 1; }
grep -q 'invalid transfer count' "$d/log"
grep -q 'unavailable byte transfer' "$d/log"
echo "PASS console, reader, errors, profiles and service identity (native $native)"
