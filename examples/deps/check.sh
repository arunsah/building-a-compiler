#!/bin/sh
# From the companion root. Interpreter checks run on either host.
set -eu
ava=${AVA:-./ava}
dir=examples/deps
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
# Compare entire cycle paths even when the temporary root has no spaces.
t="$scratch/two words"
mkdir "$t"
"$ava" test "$dir/search.ava"
"$ava" test "$dir/sources.ava"
"$ava" build "$dir/main.ava" "$t/deps"
chmod +x "$t/deps"
if [ "$(uname -sm)" != 'Linux x86_64' ]; then echo 'Built Linux dependency tool'; exit 0; fi
cp -R "$dir/diamond" "$t/"
cd "$t"
d=$(pwd -P)/diamond
root=diamond/root.list
printf '%s\n' "$d"/shared.list "$d"/left.list "$d"/right.list "$d"/root.list '4 sources, 5 dependencies' >expected
./deps "$root" >order
cmp expected order
(cd diamond && ../deps root.list) | cmp expected -
./deps "$root" --why ./shared.list >why
test "$(head -1 why)" = "$d/root.list -> $d/left.list -> $d/shared.list"
test "$(wc -l <why)" -eq 4
grep -Fqx "$d/left.list:2:1  ././shared.list -> $d/shared.list" why
./deps "$root" --dependents shared.list >reverse
printf '%s\n' "direct  $d/left.list" "direct  $d/right.list" "indirect  $d/root.list" | cmp reverse -
printf 7 >report
./deps "$root" --graph -o report
test "$(wc -l <report)" -eq 6
cp report old
fail() {
    status=0
    ./deps "$@" -o report >stdout 2>error || status=$?
    test "$status" -eq 1 && test ! -s stdout && test -s error || { cat error; exit 1; }
    cmp old report
}
fail "$root" --why missing
fail "$root" --unknown
ln diamond/left.list alias
if ./deps "$root" -o alias 2>error; then exit 1; fi
grep -q 'cannot publish' error
printf './left.list\n' >diamond/shared.list
fail "$root"
grep -q 'shared.list:1:1: circular dependency' error
sed -n '2,4s/^ *//p' error >chain
printf '%s\n' "$d/left.list" "$d/shared.list" "$d/left.list" | cmp chain -
: >diamond/shared.list
printf './right.list\n./left.list\n' >diamond/swapped
./deps diamond/swapped --why shared.list >why
test "$(head -1 why)" = "$d/swapped -> $d/right.list -> $d/shared.list"
: >diamond/only
./deps diamond/only --why only >why
test "$(cat why)" = "$d/only"
./deps diamond/only --dependents only >reverse
test ! -s reverse
printf './only\n' >diamond/only
fail diamond/only
sed -n '2,3s/^ *//p' error >chain
printf '%s\n' "$d/only" "$d/only" | cmp chain -
printf 'missing\n' >>diamond/right.list
fail "$root"
grep -q 'right.list:2:1: cannot load' error
for bad in '/absolute' 'a\000b' '\377' ; do
    printf '%b\n' "$bad" >bad
    fail bad
done
mkdir -p src lib/sub
ln -s ../lib/sub src/link
printf 'leaf\n' >lib/a
ln lib/a src/a
touch lib/leaf src/leaf
printf '\r\nlink/../a\r\n../lib/a\r\na' >src/all
./deps src/all --graph >paths
grep -Fq "all:2:1  link/../a -> $(pwd -P)/lib/a" paths
grep -Fq '5 sources, 5 dependencies' paths
touch ' # λ '
printf ' # λ ' >spaces
./deps spaces --graph | grep -Fq 'spaces:1:1   # λ  -> '
# Only the second root edge gives the shortest chain.
printf 'diamond/left.list\ndiamond/shared.list\n' >short
./deps short --why diamond/shared.list >witness
test "$(head -1 witness)" = "$(pwd -P)/short -> $d/shared.list"
# Grow both tables. Read the use in the oldest source after all insertions.
i=0
while [ "$i" -lt 128 ]; do
    printf 'f%s\n' "$((i+1))" >"f$i"
    i=$((i+1))
done
printf '%06000d' 0 | tr 0 '\n' >f128
./deps f0 --graph >deep
grep -q 'f0:1:1  f1 -> ' deep
grep -q '129 sources, 128 dependencies' deep
dd if=/dev/zero of=large bs=1048577 count=1 2>/dev/null
fail large
grep -q 'limit exceeded' error
# Distinct names for one inode still consume separate snapshot budgets.
dd if=/dev/zero bs=1048576 count=1 2>/dev/null | tr '\000' '\n' >full
i=1
while [ "$i" -le 16 ]; do
    ln full "page$i"
    echo "page$i" >>many
    i=$((i+1))
done
fail many
grep -q 'many:16:1: cannot load' error
grep -q 'limit exceeded' error
test -z "$(find . -name '.ava-output-*' -print)"
echo 'PASS dependency reports, aliases, growth, cycles and preserved outputs'
