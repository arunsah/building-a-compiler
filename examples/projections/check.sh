#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for source in examples/projections/*.ava; do
    name=$(basename "$source" .ava)
    test "$(./ava eval "$source")" = 42
    ./ava build "$source" "$tmp/$name"
    if [ "$(uname -sm)" = 'Linux x86_64' ]; then
        chmod +x "$tmp/$name"
        code=0
        "$tmp/$name" || code=$?
        test "$code" = 42
    fi
    echo "$name passed"
done
# Check the helper, not the unrelated public wrapper in the same object.
for name in graph model compact; do
    ./ava show asm "examples/projections/$name.ava" --as-library |
        sed -n '/^__ava_0_/,/^    ret$/p' > "$tmp/$name.s"
    grep -q '^    ret$' "$tmp/$name.s"
done
grep -q '^    sub rsp, 48$' "$tmp/graph.s"
grep -q '^    sub rsp, 64$' "$tmp/model.s"
grep -q '^    sub rsp, 96$' "$tmp/compact.s"
grep -q '^    rep movsb$' "$tmp/compact.s"

# Identical inputs must not silently invalidate the before/after experiment.
if python3 -B examples/projections/measure.py ./ava ./ava >"$tmp/report" 2>&1; then
    exit 1
fi
grep -q 'identical compiler binaries' "$tmp/report"
python3 -B examples/projections/verify.py
