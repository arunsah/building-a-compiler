#!/bin/sh
set -eu
ava=${AVA:-./ava}
d=examples/inspection
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
cat > "$t/expected" <<'EOF'
[[9, 11], [5, 7], [1, 3]]
...
[1, 2, ...]
[]
[0, 8] [] [2, 0, 3] [[], []]
[1, 2, 3, 4]
[[[1, 2, 3, 4], [5, 6, 7, 8], [9, 10, 11, 12]], [[1, 2, 3, 4], [5, 6, 7, 8], [9, 10, 11, 12]]]
[1, 2, ..., 7, 99]
[1, 2, 3, 4, 5, 6, 7, 99]
[1, ..., 99]
[[1, 2, ...], ...]
[..., ..., ...]
λ🙂...
EOF
"$ava" run "$d/views.ava" > "$t/views.txt"
cmp "$t/views.txt" "$t/expected"
"$ava" run "$d/order.ava" > "$t/order.txt"
grep -Fx 'ArrayDeque[2, 3, 4, 5]' "$t/order.txt"
grep -Fx 'ArrayStack[20, 10]' "$t/order.txt"
grep -Fx 'TreeMap[1: 10, 2: 20, 3: 30]' "$t/order.txt"
for key in 1 2 3; do grep '^HashMap' "$t/order.txt" | grep -Fq "$key: ${key}0"; done
: >"$t/constant.txt"
: >"$t/quota.txt"
: >"$t/grid.txt"
test "$("$ava" eval "$d/quota.ava")" = 42
test "$("$ava" eval "$d/constant.ava")" = 42
for name in constant quota grid order views; do
    "$ava" build "$d/$name.ava" "$t/$name"
    if test "$(uname -sm)" = 'Linux x86_64'; then
        chmod +x "$t/$name"
        status=0
        "$t/$name" >"$t/actual" || status=$?
        case $name in quota|constant) test "$status" = 42;; grid) test "$status" = 83;; *) test "$status" = 0;; esac
        cmp "$t/actual" "$t/$name.txt"
    fi
done
measure() {
    bytes=$("$ava" eval "$t/sample.ava" --profile "$t/profile-$1")
    leaves=$(awk '$1=="function" && $NF=="sample" {print $5}' "$t/profile-$1")
    echo "$1 bytes=$bytes leaves=$leaves"
    test "$bytes" = "$2" && test "$leaves" = "$3" || exit 1
}
for n in 1 4 5 6 8 128 256 512 1024; do
    end=$((n-1))
    sed -e "s/\[8, 8\]/[$n, $n]/" -e "s/\[7, 7\]/[$end, $end]/" "$d/grid.ava" >"$t/sample.ava"
    case $n in 1) measure 1 6 1;; 4) measure 4 58 16;; 5) measure 5 87 25;; *) measure "$n" 83 16;; esac
done
sed 's/let chosen = view/let chosen = full(view)/' "$d/grid.ava" >"$t/sample.ava"
measure full-8 210 64
sed 's/let chosen = view/let chosen = full(view)/;s/\[8, 8\]/[128, 128]/;s/\[7, 7\]/[127, 127]/' "$d/grid.ava" >"$t/sample.ava"
measure full-128 49410 16384
echo 'preview checks passed'
