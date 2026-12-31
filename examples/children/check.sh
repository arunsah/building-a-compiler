#!/bin/sh
set -eu
d=examples/children
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
ava=${AVA:-"$PWD/ava"}
case "$ava" in /*) ;; *) ava="$PWD/$ava";; esac
cc -std=c17 -pedantic -Wall -Wextra -Werror "$d/control.c" -o "$t/control"
mkdir "$t/with space"
printf '*' >"$t/with space/relative"
export AVA_CHILD_TEST=yes
"$ava" run "$d/echo.ava" >"$t/out"
printf 'two words\n' > "$t/want"
cmp "$t/out" "$t/want"
test "$("$ava" eval "$d/lab.ava" -- "$t/control" "$t/with space")" = 42
printf 'fn main() -> i32 {\n    let x = 1\n    x = 42\n    x\n}\n' > "$t/answer.ava"
"$ava" run "$d/one.ava" -- "$ava" "$t"
for src in echo lab one; do
    "$ava" build "$d/$src.ava" "$t/$src"
    chmod +x "$t/$src"
done
if test "$(uname -sm)" = 'Linux x86_64'; then
    "$t/echo" > "$t/out"
    cmp "$t/out" "$t/want"
    code=0
    "$t/lab" "$t/control" "$t/with space" || code=$?
    test "$code" = 42
    "$t/one" "$ava" "$t"
fi
sed 's/x = 42/missing()/' "$t/answer.ava" > "$t/other"
mv "$t/other" "$t/answer.ava"
code=0
"$ava" run "$d/one.ava" -- "$ava" "$t" || code=$?
test "$code" = 6
echo 'process checks passed'
