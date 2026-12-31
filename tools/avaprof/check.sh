#!/bin/sh
set -eu
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
tool=tools/avaprof
./ava test "$tool/checks.ava"
./ava eval examples/sum-even.ava --profile "$d/small" > "$d/out"
sed 's/<= 12/<= 13/' examples/sum-even.ava > "$d/edit.ava"
./ava eval "$d/edit.ava" --profile "$d/long" > "$d/out"
./ava eval examples/profiles/calls.ava --profile "$d/calls" > "$d/out"
# The shell removes trailing line feeds. The sentinel protects the last one.
read_small() {
    data=$(cat "$1"; printf .)
    ./ava eval "$tool/count.ava" -- "${data%.}"
}
test "$(read_small "$d/small")" = 265
test "$(read_small "$d/long")" = 283
test "$(read_small "$d/calls")" = 87
sed 's/10 29 12 1/29 10 12 1/' "$d/small" > "$d/broken"
test "$(read_small "$d/broken")" = -1
./ava build "$tool/main.ava" "$d/prof"
chmod +x "$d/prof"
echo 'PASS interpreter reader and native build'
if [ "$(uname -s)-$(uname -m)" = Linux-x86_64 ]; then
    "$d/prof" summary "$d/small" | grep -Fx 'Result 42   IR dispatches 265   Branch outcomes 4/4'
    "$d/prof" compare "$d/small" "$d/long" > "$d/diff"
    grep -F 'visits 13 -> 14   true 12 -> 13   false 1 -> 1' "$d/diff"
    if "$d/prof" compare "$d/calls" "$d/small" > "$d/out" 2>"$d/error"; then exit 1; fi
    grep -F 'Cannot pair' "$d/error"
    if "$d/prof" summary "$d/broken" > "$d/out" 2>"$d/error"; then exit 1; fi
    grep -F 'inconsistent counts' "$d/error"
    test ! -s "$d/out"
    ./ava eval examples/diff/fit.ava --profile "$d/fit" > "$d/out"
    "$d/prof" summary "$d/fit" > "$d/large"
    head -1 "$d/large"
    echo 'PASS native summary and comparison'
fi
