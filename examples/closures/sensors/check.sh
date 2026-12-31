#!/bin/sh
set -eu
ava=${1:-./ava}
dir=examples/closures/sensors
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cp "$dir/rules.ava" "$work"
trial() {
    actual=$("$ava" eval "$work/main.ava")
    echo "$1 -> $actual"
    test "$actual" = "$2"
}
sed 's/a + b/a * 100 + b/' "$dir/main.ava" >"$work/main.ava"
trial rows 2418
sed 's/\.filter(crossing(limit)).take(2)/.take(2).filter(crossing(limit))/' "$dir/main.ava" >"$work/main.ava"
trial quota 18
cp "$dir/main.ava" "$work"
sed 's/was_high = high/was_high = false/' "$dir/rules.ava" >"$work/rules.ava"
trial reset 45
sed 's/sample > limit/sample >= limit/' "$dir/rules.ava" >"$work/rules.ava"
trial inclusive 216
sed '/let high =/i\
        if sample == 99 { let _ = 1 / (sample - 99) }
' "$dir/rules.ava" >"$work/rules.ava"
trial tail 42
