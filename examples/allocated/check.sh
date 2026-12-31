#!/bin/sh
# Run from the companion root. Set AVA to use a separate build.
set -eu
ava=${AVA:-./ava}
dir=examples/allocated
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
native=false
if [ "$(uname -s)-$(uname -m)" = Linux-x86_64 ]; then native=true; fi

check_program() {
    src=$1
    expected=$2
    output="$work/$(basename "$src" .ava)"
    actual=$("$ava" eval "$src")
    if [ "$actual" != "$expected" ]; then
        echo "$src returned $actual, expected $expected" >&2
        exit 1
    fi
    "$ava" build "$src" "$output"
    if "$native"; then
        chmod +x "$output"
        status=0
        "$output" || status=$?
        if [ "$status" != "$(((expected + 256) % 256))" ]; then
            echo "Unexpected native status $status for $src" >&2
            exit 1
        fi
    fi
}

"$ava" test "$dir"
for src in "$dir"/*.ava; do
    case $(basename "$src" .ava) in
        extents) expected=264 ;;
        shape) expected=70 ;;
        partial) expected=21 ;;
        *) expected=42 ;;
    esac
    check_program "$src" "$expected"
done

# The same input distinguishes retiring both grants from reclaiming their bytes.
sed '/^    defer workspace.reset()/d' "$dir/scanner.ava" > "$work/no-reset.ava"
sed 's/storage: \[96\]u8/storage: [48]u8/' "$dir/scanner.ava" > "$work/short.ava"
check_program "$work/no-reset.ava" -2
check_program "$work/short.ava" -1

for src in "$dir"/errors/*.ava; do
    case $(basename "$src" .ava) in
        borrowed) message="while it is borrowed" ;;
        constant) message="a constant requires Copy" ;;
        error) message="the propagated error type" ;;
        escape|escape-tuple) message="returned value depends on a local allocator" ;;
        fields) message="cannot prove equal dimensions" ;;
        immutable) message="cannot assign to immutable binding" ;;
        moved) message="used after being moved" ;;
        named|unstable) message="expected the same immutable extent" ;;
        rank-zero) message="invalid runtime array rank" ;;
        repeated) message="incompatible dimension" ;;
        scalar) message="expected '[?]i32' as the initialiser" ;;
        seed) message="does not satisfy 'Copy'" ;;
        shape) message="conflicting dimension" ;;
        stale) message="access would invalidate a live allocation" ;;
        strided) message="a view cannot be used as an owned value" ;;
        unknown) message="cannot determine the array shape" ;;
        *) echo "Missing diagnostic for $src" >&2; exit 1 ;;
    esac
    status=0
    "$ava" check "$src" > "$work/log" 2>&1 || status=$?
    if [ "$status" != 1 ] || ! grep -Fq "$message" "$work/log"; then
        echo "Expected '$message' from $src" >&2
        cat "$work/log" >&2
        exit 1
    fi
done
echo "Runtime array checks passed. Native execution on this host = $native."
