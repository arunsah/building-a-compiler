#!/bin/sh
set -eu
ava=${AVA:-./ava}
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
unset AVA_ARENA_SIZE AVA_VM_MEMORY AVA_MEMORY
reject() {
    pattern=$1; shift
    if "$@" >"$d/out" 2>"$d/err"; then echo "unexpected success $*" >&2; exit 1; fi
    grep -F -- "$pattern" "$d/err" >/dev/null || { cat "$d/err"; exit 1; }
}
batch=examples/host-files/batch.ava
motion=examples/limits/motion.ava
"$ava" info >"$d/info"
grep -F '256 MiB (default)' "$d/info"
grep -F '64 MiB (default)' "$d/info"
for value in 0 -1 +2 1.5MiB 1M 1Mi 2KiBB 4GiB 4294967296 184467440737095516160; do
    reject 'invalid size' "$ava" info --arena "$value"
done
reject 'expected a value' "$ava" run "$batch" --arena
reject 'duplicate' "$ava" eval --arena 1 --arena 2 42
reject 'AVA_VM_MEMORY' env AVA_VM_MEMORY=b "$ava" eval 42
env AVA_ARENA_SIZE=x AVA_VM_MEMORY=x "$ava" eval --info --arena 1GiB --vm-memory 2MB 42 >"$d/out" 2>"$d/err"
test "$(cat "$d/out")" = 42
grep -F '1024 MiB (--arena)' "$d/err"
grep -F '2000000 bytes (--vm-memory)' "$d/err"
for size in 1KB 2MB 3GB 4KiB 5MiB 1GiB 4294967295; do
    "$ava" info --arena "$size" >/dev/null
done
printf 'bytes 12582912\nfull\n' >"$d/full"
printf 'bytes 12582912\nreserved\n' >"$d/ok"
"$ava" run "$batch" --arena 12582911 >"$d/out"
diff -u "$d/full" "$d/out"
AVA_ARENA_SIZE=12MiB AVA_VM_MEMORY=64KiB "$ava" run "$batch" >"$d/out"
diff -u "$d/ok" "$d/out"
"$ava" eval "$batch" --arena 96MiB --vm-memory 64KiB >"$d/out"
echo 0 >>"$d/ok"
diff -u "$d/ok" "$d/out"
"$ava" run "$batch" --arena 1 -- --arena 16MiB >"$d/out"
diff -u "$d/full" "$d/out"
reject 'storage limit exceeded' "$ava" run "$batch" --vm-memory 1
test ! -s "$d/out"
echo 'fn main() -> i32 { var bytes: [8192]u8 = 0; bytes[42] as i32 }' >"$d/fixed.ava"
reject 'storage limit exceeded' "$ava" run "$d/fixed.ava" --arena 128MiB --vm-memory 4KiB
"$ava" run "$d/fixed.ava" --vm-memory 64KiB
printf 'changed 256 parent bytes 1024\nchanged 512 parent bytes 1024\nchanged 0 parent bytes 1024\n' >"$d/expected"
"$ava" run "$motion" >"$d/out"
diff -u "$d/expected" "$d/out"
sed '/var temp = work.scratch()/d;s/allocator = temp/allocator = work/g' "$motion" >"$d/direct.ava"
sed 's/3 \* KiB/3071/' "$motion" >"$d/small.ava"
for name in direct small; do
    status=0
    "$ava" run "$d/$name.ava" >"$d/out" || status=$?
    test "$status" = 1
    if test "$name" = direct; then grep -x 'changed 256 parent bytes 3072' "$d/out"; fi
    grep -x 'allocation failed' "$d/out"
done
"$ava" build "$motion" -o "$d/motion"
"$ava" build "$batch" -o "$d/batch"
if test "$(uname -sm)" = 'Linux x86_64'; then
    "$d/motion" >"$d/out"
    diff -u "$d/expected" "$d/out"
    "$d/batch" >"$d/out"
    grep -x reserved "$d/out"
fi
echo 'memory controls passed'
