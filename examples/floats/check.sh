#!/bin/sh
set -eu
ava=$(cd "$(dirname "${AVA:-./ava}")" && pwd)/$(basename "${AVA:-./ava}")
src=examples/floats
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
for name in literals comparison; do
    test "$("$ava" run "$src/$name.ava")" = 42
    "$ava" build "$src/$name.ava" "$work/$name"
    run_native "$name"
done
reject() {
    printf 'fn main() -> i32 { let x = %s; 0 }\n' "$1" >"$work/error.ava"
    if "$ava" check "$work/error.ava" >"$work/log" 2>&1; then exit 1; fi
    grep -F "$2" "$work/log" >/dev/null || { cat "$work/log"; exit 1; }
}
reject '65520.0f16' 'out of range'
reject '1e+' 'expected a decimal digit'
reject '1.0u32' 'invalid floating suffix'
reject '1.0 & 1.0' 'operator requires an integer'
echo "ok — floating point (native $native)"
