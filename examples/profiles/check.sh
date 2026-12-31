#!/bin/sh
# Run at the companion root. Only the temporary directory is written.
set -eu
ava=$PWD/ava
here=examples/profiles
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
reject() {
    if "$@" > "$d/out" 2> "$d/err"; then echo "Unexpected success: $*" >&2; exit 1; fi
    test -s "$d/err"
}
"$ava" test "$here/pairs.ava"
for spec in 'L 12 42 12 6' 'S 12 30 11 5' 'L 13 42 13 6' 'S 13 42 12 6'; do
    set -- $spec
    op='<'
    if test "$1" = L; then op='<='; fi
    sed "s/<= 12/$op $2/" examples/sum-even.ava > "$d/main.ava"
    file="$d/$1 $2.avp"
    test "$("$ava" eval "$d/main.ava")" = "$3"
    test "$("$ava" eval "$d/main.ava" --profile "$file")" = "$3"
    grep -qx "block 5 $((1+$4)) 5 branch 0 5 5 10 29 $4 1" "$file"
    grep -qx "block 10 $4 7 branch 0 6 9 17 23 $5 $(($4-$5))" "$file"
    grep -qx 'end 1 6' "$file"
done
grep -qx 'function 0 0 1 1 265 main' "$d/L 12.avp"
"$ava" eval examples/sum-even.ava --profile "$d/repeat" > "$d/run"
cmp "$d/L 12.avp" "$d/repeat"
test "$("$ava" eval "$here/calls.ava" --profile "$d/calls")" = 42
grep -qx 'function 0 0 1 6 12 twice' "$d/calls"
grep -qx 'function 1 0 3 7 66 countdown' "$d/calls"
grep -qx 'block 4 0 4 return' "$d/calls"
test "$("$ava" eval examples/process/argc.ava --profile "$d/args" -- --profile "$d/unused")" = 2
grep -Eq '^function [0-9]+ [0-9]+ [0-9]+ 1 [1-9][0-9]* launch_arguments$' "$d/args"
test "$(LINES_PREFIX=h "$ava" eval examples/process/argcount.ava --profile "$d/context" -- hi bye)" = 1
grep -Eq '^function [0-9]+ [0-9]+ [0-9]+ 1 [1-9][0-9]* launch_context$' "$d/context"
# Reuse a read-only descriptor to make the final answer unwritable.
if "$ava" eval examples/sum-even.ava --profile "$d/complete" < "$d/repeat" >&0 2>"$d/error"; then exit 1; fi
grep -q 'could not write the program result' "$d/error"
cmp "$d/complete" "$d/repeat"
test ! -e "$d/unused"
printf 'fn जोड(एक: i32) -> i32 { एक + 1 }\nfn main() -> i32 { जोड(41) }\n' > "$d/name.ava"
test "$("$ava" eval "$d/name.ava" --profile "$d/name")" = 42
grep -q ' जोड$' "$d/name"
reject "$ava" run "$here/fault.ava" --profile "$d/no"
grep -q 'zero divisor' "$d/err"
printf 'fn main() -> i32 { undefined() }\n' > "$d/bad.ava"
reject "$ava" run "$d/bad.ava" --profile "$d/no"
reject "$ava" run "$here/calls.ava" --profile "$d/no" --profile "$d/no2"
reject "$ava" run "$here/calls.ava" --profile
reject "$ava" check "$here/calls.ava" --profile "$d/no"
reject "$ava" run "$here/calls.ava" --profile "$d/absent/file"
reject "$ava" run "$here/calls.ava" --profile "$d/repeat"
cmp "$d/L 12.avp" "$d/repeat"
test ! -e "$d/no"
test ! -e "$d/no2"
printf 'PASS profiles, calls, Unicode, forwarding, failures and existing output\n'
