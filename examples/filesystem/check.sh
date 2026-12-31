#!/bin/sh
set -eu
ava=${AVA:-./ava}
dir=examples/filesystem
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
"$ava" test lib/std/fs/path.ava
"$ava" test lib/std/fs/fs.ava
reject() {
    status=0
    "$ava" check "$dir/errors/$1.ava" >"$t/error" 2>&1 || status=$?
    if test "$status" != 1 || ! grep -Fq "$2" "$t/error"; then cat "$t/error"; exit 1; fi
}
reject repeat 'used after being moved'
reject growth 'conflicts with a live borrow'
reject stale 'conflicts with a live borrow'
for name in paths components; do
    test "$("$ava" eval "$dir/$name.ava")" = 42
done
for file in "$dir"/*.ava; do
    name=$(basename "$file" .ava)
    "$ava" build "$file" "$t/$name"
    chmod +x "$t/$name"
done
sed 's/self.file.write_all(bytes) catch/fail_write(self.file, bytes) catch/;s/os.sync(base)/fail_second_sync(base)/' lib/std/fs/fs.ava >"$t/faults.ava"
cat "$dir/faults.ava.inc" >>"$t/faults.ava"
"$ava" build "$t/faults.ava" "$t/faults"
chmod +x "$t/faults"
case "$ava" in /*) ;; *) ava="$PWD/$ava";; esac
dir="$PWD/$dir"
run_workspace() (
mode=$1
mkdir "$t/$mode"
cd "$t/$mode"
invoke() {
    app=${1#./}
    shift
    if test "$mode" = native; then "$t/$app" "$@"
    elif test "$app" = faults; then "$ava" run "$t/faults.ava" -- "$@"
    else "$ava" run "$dir/$app.ava" -- "$@"; fi
}
expect() {
    want=$1; shift
    actual=0
    invoke "$@" || actual=$?
    if test "$actual" != "$want"; then echo "$* returned $actual, expected $want" >&2; exit 1; fi
    echo "PASS $*"
}
mkdir -p src/sub reports
printf 42 > src/a.ava
printf 7 > src/b.ava
printf test > src/note
ln -s a.ava src/link.ava
printf 42 > regular
raw=$(printf 'caf\377')
if ! ln regular "$raw" 2>/dev/null; then
    # Some file systems cannot represent a name with an invalid UTF-8 byte.
    raw='with spaces'
    ln regular "$raw"
    skip_invalid=true
fi
ln -s absent dangling
ln -s loop loop
expect 42 ./components
expect 42 ./paths
expect 42 ./lookup "$raw"
mkdir pair
touch pair/abc.ava pair/def.ava
printf 999 >direct
ln direct alias
expect 42 ./changes
test "$(cat direct)" = 7
test "$(cat alias)" = 42
test ! -L dangling
expect 42 ./entries
printf 7 >previous
expect 42 ./faults
test "$(cat previous)" = 7
test "$(cat synced)" = 9
expect 42 ./held
expect 42 ./publish
test "$(cat reports/build/value)" = 42
test "$(cat reports/race)" = 7
test "$(cat reports/renamed)" = 7
test ! -e reports/aborted
test ! -e reports/unused
test "$(invoke ./inventory src reports)" = '2 1'
printf 'a.ava\nb.ava\n' >wanted
cmp wanted reports/inventory.txt
dd if=/dev/zero of=src/a.ava bs=1025 count=1 2>/dev/null
expect 11 ./inventory src reports
cmp wanted reports/inventory.txt
printf 42 >src/a.ava
printf 4 >src/c.ava
if [ "${skip_invalid:-false}" = false ]; then
printf x >"src/$raw.ava"
expect 13 ./inventory src reports
cmp wanted reports/inventory.txt
rm "src/$raw.ava"
fi
test "$(invoke ./inventory src reports)" = '3 1'
printf 'c.ava\n' >>wanted
cmp wanted reports/inventory.txt
test -z "$(find . -name '.ava-output-*' -print)"
echo 'PASS inventory and staged outputs'
)
run_workspace interpreter
if [ "$(uname -sm)" = 'Linux x86_64' ]; then run_workspace native; fi
