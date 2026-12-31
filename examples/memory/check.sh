#!/bin/sh
# Run from the companion root. AVA may point to a separate compiler build.
set -eu
ava=${AVA:-./ava}
dir=examples/memory
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
"$ava" test "$dir"
native=false
if [ "$(uname -s)" = Linux ] && [ "$(uname -m)" = x86_64 ]; then native=true; fi

for file in "$dir"/*.ava; do
    name=$(basename "$file" .ava)
    case $name in
        placement) expected=1211 ;;
        instances) expected=84 ;;
        *) expected=42 ;;
    esac
    actual=$("$ava" eval "$file")
    if [ "$actual" != "$expected" ]; then
        echo "$name returned $actual, expected $expected" >&2
        exit 1
    fi
    "$ava" build "$file" "$work/$name"
    if "$native"; then
        chmod +x "$work/$name"
        status=0
        "$work/$name" || status=$?
        if [ "$status" != "$((expected % 256))" ]; then
            echo "$name exited with $status, expected $((expected % 256))" >&2
            exit 1
        fi
    fi
done

for file in "$dir"/errors/*.ava; do
    case $(basename "$file" .ava) in
        escape|escape-backing|escape-error) message="returned value depends on a local allocator" ;;
        const-owner) message="a constant requires Copy" ;;
        layout) message="cannot directly construct 'Layout'" ;;
        move-owner) message="used after being moved" ;;
        noncopy) message="does not satisfy 'Copy'" ;;
        private) message="expected private std/memory operation" ;;
        provider-contract) message="reserve must preserve existing allocations" ;;
        replaced-in-helper) message="cannot store an allocation through a borrowed destination" ;;
        whole-arena) message="owner access conflicts with a live borrow" ;;
        *) message="access would invalidate a live allocation or its backing storage" ;;
    esac
    status=0
    "$ava" check "$file" >"$work/log" 2>&1 || status=$?
    if [ "$status" != 1 ] || ! grep -Fq "$message" "$work/log"; then
        echo "Expected '$message' from $file" >&2
        cat "$work/log" >&2
        exit 1
    fi
done
echo "Memory checks passed. Native execution on this host = $native."
