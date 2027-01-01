#!/bin/sh
# Run from the companion root with AVA=/path/to/ava sh examples/units/check.sh.
set -eu
ava=${AVA:-./ava}
src=examples/units
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
printf 'budget 256 MiB\nimages 98304 KiB\nbytes left 167772160\n' >"$tmp/sizes.out"
printf '4 4\n4 4 4 4\n' >"$tmp/constants.out"

for name in sizes constants; do
    "$ava" run "$src/$name.ava" >"$tmp/out"
    diff -u "$tmp/$name.out" "$tmp/out"
    "$ava" build "$src/$name.ava" -o "$tmp/$name"
    if [ "$(uname -sm)" = "Linux x86_64" ]; then
        "$tmp/$name" >"$tmp/out"
        diff -u "$tmp/$name.out" "$tmp/out"
    fi
done
"$ava" test "$src/sizes.ava" >"$tmp/tests"
cat "$tmp/tests"
grep -F '3 passed, 0 failed' "$tmp/tests" >/dev/null

# Isolate the phase that used to check constants too early. No formatter,
# imports or type hint on the local is necessary to expose the discrepancy.
for sig in 'fn main()' 'fn main() -> void'; do
    printf '%s\n' 'const KiB: usize = 1024' 'const MiB: usize = 1024 * KiB' \
        "$sig { let n = 4194304usize / MiB }" >"$tmp/local.ava"
    "$ava" check "$tmp/local.ava"
done

reject() {
    printf '%s\n' "$1" "fn main() { let n = $2 }" >"$tmp/error.ava"
    if "$ava" check "$tmp/error.ava" >"$tmp/out" 2>"$tmp/err"; then
        echo 'unexpected acceptance' >&2
        exit 1
    fi
    grep -F "$3" "$tmp/err" >/dev/null || { cat "$tmp/err"; exit 1; }
}
reject 'const amount: i32 = 2' '8usize / amount' "operands of different types: 'usize' and 'i32'"
reject 'const amount: usize = 2i32' amount "expected 'usize' as the initialiser, found 'i32'"
reject 'const amount: u8 = 256' amount "integer literal is too large for 'u8'"
echo "ok — byte counts and constant annotations"
