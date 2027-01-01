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
    test "$(wc -l <"$d/err")" -ge 1
}
reject 'cannot be combined' "$ava" info --memory 16MiB --arena 8MiB
reject 'cannot be combined' "$ava" info --vm-memory 16MiB --memory 16MiB
reject 'conflicts with' env AVA_MEMORY=8MiB AVA_VM_MEMORY=1MiB "$ava" info
reject 'duplicate' "$ava" eval 42 --memory 1MiB --memory 2MiB
reject 'invalid size' "$ava" info --memory 0
reject 'invalid size' "$ava" info --memory 4GiB
env AVA_ARENA_SIZE=bad "$ava" info --memory 24MiB | grep -F '24 MiB (--memory)'
env AVA_MEMORY=bad "$ava" info --vm-memory 2MiB | grep -F '2 MiB (--vm-memory)'
env AVA_MEMORY=512MiB "$ava" info | grep -F '512 MiB (AVA_MEMORY)'
batch=examples/host-files/batch.ava
for setting in default 12MiB 13MiB 14MiB 32MiB; do
    set --
    expected=reserved
    case "$setting" in
        default) ;;
        12MiB|13MiB) set -- --memory "$setting"; expected=full ;;
        *) set -- --memory "$setting" ;;
    esac
    "$ava" run "$batch" "$@" >"$d/out" 2>"$d/err"
    printf 'bytes 12582912\n%s\n' "$expected" >"$d/want"
    cmp "$d/out" "$d/want"
    test ! -s "$d/err"
done
reject 'Increase --memory' "$ava" run "$batch" --memory 1
printf 'changed 256 parent bytes 1024 segments 2\nchanged 512 parent bytes 1024 segments 2\nchanged 0 parent bytes 1024 segments 2\n' >"$d/small.want"
printf '42 23\n' >"$d/retain.want"
printf 'changed 2073600 parent bytes 8294400 segments 2\nchanged 4147200 parent bytes 8294400 segments 2\nchanged 0 parent bytes 8294400 segments 2\n' >"$d/camera.want"
printf '56 1 96 56 33 33 0 23\n8 3 176 56 33 33 0 12\n0 4 193 33 33 33 0 0\n' >"$d/policy.want"
for name in small retain policy camera; do
    src=examples/growth/$name.ava
    if test "$name" != camera; then
        "$ava" run "$src" --memory 32MiB >"$d/out"
        diff -u "$d/$name.want" "$d/out"
    fi
    "$ava" build "$src" -o "$d/$name"
    if test "$(uname -sm)" = 'Linux x86_64'; then
        "$d/$name" >"$d/out"
        diff -u "$d/$name.want" "$d/out"
        cat "$d/out"
    fi
done
status=0
"$ava" run examples/growth/small.ava --arena 2KiB >"$d/out" || status=$?
test "$status" = 1
grep -x 'allocation failed' "$d/out"
# A reference inside a record containing a fixed array is stored in one word.
for mode in run build; do
    if test "$mode" = run; then
        set -- "$ava" run examples/growth/packed.ava
    else
        "$ava" build examples/growth/packed.ava -o "$d/packed"
        if test "$(uname -sm)" != 'Linux x86_64'; then continue; fi
        set -- "$d/packed"
    fi
    status=0
    "$@" >"$d/out" || status=$?
    test "$status" = 42
    grep -x 'sum 42' "$d/out"
done
echo 'growth checks passed'
