#!/bin/sh
set -eu
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
tool=tools/avaprof
./ava test "$tool/pages.ava"
sh examples/profiles/measure.sh "$d/m" > "$d/scores"
grep -F '64 last pairs 1 2016 1 2015 41695 44511' "$d/scores"
./ava build "$tool/main.ava" "$d/prof"
chmod +x "$d/prof"
echo 'PASS 24 measured runs, page tests and native build'
if [ "$(uname -s)-$(uname -m)" != Linux-x86_64 ]; then exit 0; fi
reject() {
    rc=0
    "$@" > "$d/out" 2> "$d/err" || rc=$?
    test "$rc" = 1
    test -s "$d/err"
    test ! -e "$d/no"
}
./ava eval examples/sum-even.ava --profile "$d/small" > "$d/out"
"$d/prof" report "$d/small" --output "$d/even page"
grep -q '4 of 4 outcomes' "$d/even page"
"$d/prof" arena --output "$d/arena"
grep -q 'Missed events 2' "$d/arena"
cp "$d/arena" "$d/copy"
reject "$d/prof" report "$d/small" --output "$d/arena"
cmp "$d/arena" "$d/copy"
"$d/prof" image > "$d/img"
test "$(od -An -tx1 -v "$d/img" | tr -d ' \n')" = '342b3200010000002a000000000000000000000000000000'
p=$d/m/pairs-last
"$d/prof" series 0 20 8 "$p-8.avp" 16 "$p-16.avp" 32 "$p-32.avp" 64 "$p-64.avp" --output "$d/series"
grep -q '2016 visits' "$d/series"
reject "$d/prof" series 0 999 8 "$p-8.avp" 16 "$p-16.avp" --output "$d/no"
reject "$d/prof" series 0 20 8 "$p-8.avp" 16 "$d/small" --output "$d/no"
sed 's/ main$/ <bad>/' "$d/small" > "$d/broken"
reject "$d/prof" report "$d/broken" --output "$d/no"
"$d/prof" compare "$p-64.avp" "$d/m/index-last-64.avp" > "$d/diff"
grep -q 'visits 2016 -> 0' "$d/diff"
echo 'PASS HTML, existing output, measurement series, failed reads and exact binary image'
