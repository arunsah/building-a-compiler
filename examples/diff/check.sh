#!/bin/sh
# Run from the companion root.
set -eu
ava=${AVA:-./ava}
dir=examples/diff
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for path in "$dir"/*.ava; do
    name=$(basename "$path" .ava)
    case "$name" in
        matrix) expected=91 ;;
        product) expected=21 ;;
        *) expected=42 ;;
    esac
    "$ava" test "$path"
    result=$("$ava" eval "$path")
    if [ "$result" != "$expected" ]; then echo "$path returned $result" >&2; exit 1; fi
    "$ava" build "$path" "$tmp/$name"
    if [ "$(uname -sm)" = 'Linux x86_64' ]; then
        chmod +x "$tmp/$name"
        status=0
        "$tmp/$name" || status=$?
        if [ "$status" -ne "$expected" ]; then echo "$name exited with $status" >&2; exit 1; fi
        echo "ELF $name returned $status"
    fi
done
reject() {
    cp "$dir/rejected/$1.inc" "$tmp/bad.ava"
    status=0
    "$ava" "$2" "$tmp/bad.ava" >"$tmp/log" 2>&1 || status=$?
    if [ "$status" != 1 ] || ! grep -Fq "$3" "$tmp/log"; then
        cat "$tmp/log" >&2
        exit 1
    fi
    echo "Rejected $1 during $2"
}
reject alias check "cannot take exclusive access"

# Keep file length and modification time fixed when changing a transitive input.
mkdir "$tmp/changed"
cp -pR "$dir/model" "$dir/fit.ava" "$tmp/changed/"
schedule="$tmp/changed/model/schedule.ava"
test "$("$ava" eval "$tmp/changed/fit.ava")" = 42
sed 's/0\.25/0.00/' "$dir/model/schedule.ava" > "$schedule"
touch -r "$dir/model/schedule.ava" "$schedule"
test "$(wc -c < "$schedule")" = "$(wc -c < "$dir/model/schedule.ava")"
test "$("$ava" eval "$tmp/changed/fit.ava")" = 39
"$ava" build "$tmp/changed/fit.ava" "$tmp/changed-fit"
if [ "$(uname -sm)" = 'Linux x86_64' ]; then
    chmod +x "$tmp/changed-fit"
    status=0
    "$tmp/changed-fit" || status=$?
    test "$status" = 39
fi
echo "Changed schedule returned 39"

# Drop the right edge in a private module. The numerical check must disagree.
mkdir "$tmp/mutant"
cp -R "$dir/model" "$tmp/mutant/"
sed '/adj\[b\] += d \* value\[a\]/d' lib/std/diff/diff.ava > "$tmp/mutant/broken.ava"
sed 's@"std/diff"@"../broken.ava"@' "$dir/model/line.ava" > "$tmp/mutant/model/line.ava"
sed 's@"std/diff"@"./broken.ava"@' "$dir/gradient.ava" > "$tmp/mutant/gradient.ava"
test "$("$ava" eval "$tmp/mutant/gradient.ava")" = -1
echo "Numerical oracle detected the missing contribution"

# Use the wrong factor in the right derivative. Squares alone would miss it.
sed 's/adj\[b\] += d \* value\[a\]/adj[b] += d * value[b]/' lib/std/diff/diff.ava > "$tmp/mutant/wrong.ava"
sed 's|"std/diff"|"./wrong.ava"|' "$dir/product.ava" > "$tmp/mutant/mixed.ava"
test "$("$ava" eval "$tmp/mutant/mixed.ava")" = -1
echo "Unequal inputs detected the wrong factor"
