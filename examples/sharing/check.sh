#!/bin/sh
# Run from the companion root. Keep all generated files out of the source tree.
set -eu
ava=${AVA:-./ava}
dir=examples/sharing
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
native=false
if [ "$(uname -sm)" = 'Linux x86_64' ]; then native=true; fi

reject() {
    reason=$1
    shift
    status=0
    "$ava" "$@" >"$work/log" 2>&1 || status=$?
    if [ "$status" -ne 1 ] || ! grep -Fq "$reason" "$work/log"; then
        echo "Expected '$reason' from $*" >&2
        cat "$work/log" >&2
        exit 1
    fi
}

"$ava" test "$dir"
set -- examples/memory/boxes.ava examples/allocated/scanner.ava examples/providers/scratch.ava
for src do
    "$ava" test "$src"
done
for src in "$dir"/*.ava "$@"; do
    if [ "$src" = "$dir/pages.ava" ]; then
        reject 'Linux system calls require native execution' run "$src"
    else
        answer=$("$ava" run "$src")
        if [ "$answer" != 42 ]; then
            echo "$src produced $answer, expected 42" >&2
            exit 1
        fi
    fi
    program="$work/$(basename "$src" .ava)"
    "$ava" build "$src" "$program"
    if "$native"; then
        chmod +x "$program"
        status=0
        "$program" >"$work/log" 2>&1 || status=$?
        if [ "$status" -ne 42 ] || [ -s "$work/log" ]; then
            echo "$src exited with $status, expected 42 and no output" >&2
            cat "$work/log" >&2
            exit 1
        fi
    fi
    echo "PASS $src"
done

for src in "$dir"/errors/*.ava examples/memory/errors/escape*.ava \
    examples/allocated/errors/escape-tuple.ava examples/providers/errors/escape.ava; do
    case "$src" in
        */returned-local.ava) reason='cannot return a loan of local storage' ;;
        */returned-reference.ava) reason='as the function result' ;;
        */returned-view.ava) reason='cannot return a local view descriptor' ;;
        */overlap.ava) reason='cannot take exclusive access while this binding is borrowed' ;;
        */replace-borrowed.ava) reason='owner access conflicts with a live borrow' ;;
        */two-owners.ava) reason="value 'image' is used after being moved" ;;
        */escape*.ava|*/local-*.ava) reason='returned value depends on a local allocator or local backing storage' ;;
        *) echo "Missing expected diagnostic for $src" >&2; exit 1 ;;
    esac
    reject "$reason" check "$src"
    echo "REJECT $src"
done
for src in examples/memory/errors/reset-after-read.ava examples/memory/errors/move-provider.ava \
    examples/memory/errors/second-arena.ava examples/memory/errors/write-backing.ava \
    examples/providers/errors/grow.ava; do
    reject 'access would invalidate a live allocation or its backing storage' check "$src"
    echo "REJECT $src"
done
reject "cannot move 'a' while it is borrowed" check examples/allocated/errors/borrowed.ava
echo "REJECT examples/allocated/errors/borrowed.ava"

# Exercise these relationships across independently compiled libraries, too.
AVA="$ava" sh examples/providers/check-boundary.sh
