#!/bin/sh
set -eu
ava=$(cd "$(dirname "${AVA:-./ava}")" && pwd)/$(basename "${AVA:-./ava}")
src=examples/integers
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
native=false
if [ "$(uname -sm)" = 'Linux x86_64' ]; then native=true; fi
run_native() {
    if "$native"; then
        chmod +x "$work/$1"
        status=0
        "$work/$1" || status=$?
        test "$status" = 42 || { echo "$1 exited with $status"; exit 1; }
    fi
}
for name in widths arithmetic boundary policies mask fields conversions text; do
    test "$("$ava" eval "$src/$name.ava")" = 42
    "$ava" build "$src/$name.ava" "$work/$name"
    run_native "$name"
done
"$ava" emit obj "$src/provider.ava" "$work/arith.o" --as-library --module acme.arith
cp "$src/client.ava" "$work/"
"$ava" emit obj "$work/client.ava" "$work/client.o"
"$ava" link "$work/client.o" "$work/arith.o" "$work/client"
run_native client

reject() {
    printf 'fn main() -> i32 {\n    %s\n    0\n}\n' "$1" >"$work/error.ava"
    if "$ava" run "$work/error.ava" >"$work/log" 2>&1; then exit 1; fi
    grep -F "$2" "$work/log" >/dev/null || { cat "$work/log"; exit 1; }
}
reject 'let x: UInt[129] = 1' 'unsupported integer width'
reject 'let x = i128.from(42u128)' 'try_from'
reject 'let x = u256.from(42i128)' 'try_from'
reject 'let x = (1u4096).wide_mul(2)' 'unsupported integer width'
reject 'let x = 340282366920938463463374607431768211456u128' 'out of range'
reject 'let x = 170141183460469231731687303715884105728i128' 'out of range'
reject 'let x = -170141183460469231731687303715884105729i128' 'out of range'
reject 'let x = 42u128 + 1u256' 'right operand'
reject 'let x = 1u128 / 0' 'zero divisor'
reject 'let x = 1u128 << 128' 'shift'
reject 'let x = -170141183460469231731687303715884105728i128 / -1' 'overflow'
echo "ok — fixed integers (native $native)"
