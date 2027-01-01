#!/bin/sh
set -eu
ava=${AVA:-./ava}
src=examples/numerical
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
export AVA_SEED=0
for f in "$src"/*.ava; do
    name=$(basename "$f" .ava)
    echo "checking $name"
    "$ava" run "$f" > "$t/expected"
    "$ava" build "$f" -o "$t/program"
    if [ "$(uname -sm)" = "Linux x86_64" ]; then
        "$t/program" > "$t/native"
        diff -u "$t/expected" "$t/native"
    fi
done
"$ava" test "$src/broadcast.ava"
if "$ava" check "$src/saved-operator.inc" 2>"$t/error"; then exit 1; fi
grep -F 'live borrow' "$t/error"
"$ava" run "$src/seed.ava" --seed 42 > "$t/override"
grep -Fx '42 2632642643' "$t/override"
if "$ava" run "$src/seed.ava" --seed 18446744073709551616 2>"$t/error"; then exit 1; fi
grep -F 'unsigned decimal' "$t/error"
if AVA_SEED=bad "$ava" run "$src/context.ava" 2>"$t/error"; then exit 1; fi
grep -F "Cannot initialise random stream" "$t/error"
"$ava" eval examples/structures/methods/primitive/stored.ava > "$t/stored"
grep -Fx 42 "$t/stored"
if AVA_SEED=+1 "$ava" run "$src/context.ava" 2>"$t/error"; then exit 1; fi
grep -F "Cannot initialise random stream" "$t/error"
if "$ava" run "$src/context.ava" --seed +1 2>"$t/error"; then exit 1; fi
grep -F 'unsigned decimal' "$t/error"

# The unrelated function has no pack. Its name must not trigger numeric methods.
# Four concrete min/max calls must only pay for the selected method bodies.
awk 'BEGIN {
    printf "fn max("
    for (i=0;i<67;i++) printf "%sx%d:i32", i?",":"", i
    print ") -> i32 { x66 }"
    print "fn main() -> i32 {"
    for (k=0;k<5;k++) {
        printf "let m%d = %s(", k, (k==4?"max":(k%2?"i32.max":"i32.min"))
        n=k==4?67:(k<2?48:46)
        for (i=0;i<n;i++) printf "%s%d", i?",":"", i
        print ")"
    }
    print "if [m0,m1,m2,m3,m4] == [0,47,0,45,66] { 0 } else { 1 } }"
}' > "$t/widths.ava"
"$ava" run "$t/widths.ava"
"$ava" build "$t/widths.ava" -o "$t/widths"
if [ "$(uname -sm)" = "Linux x86_64" ]; then "$t/widths"; fi
echo "numerical checks passed"
