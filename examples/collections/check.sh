#!/bin/sh
# Run at the companion root. AVA can select a separate compiler build.
set -eu
ava=${AVA:-./ava}
dir=examples/collections
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
native=false
if [ "$(uname -s)-$(uname -m)" = Linux-x86_64 ]; then native=true; fi
"$ava" test "$dir"
"$ava" test lib/std/collections/internal/fixed_heap_priority_queue.ava
cp "$dir/absent.inc" "$work/absent.ava"
absent() {
    status=0
    "$@" > "$work/failure" 2>&1 || status=$?
    if [ "$status" -ne 1 ] || ! grep -Fq "required lookup found no element" "$work/failure"; then
        cat "$work/failure" >&2
        exit 1
    fi
}
absent "$ava" run "$work/absent.ava"
"$ava" build "$work/absent.ava" "$work/absent"
if "$native"; then
    chmod +x "$work/absent"
    absent "$work/absent"
fi
for path in "$dir"/*.ava; do
    name=$(basename "$path" .ava)
    case "$name" in
        reservations) continue ;;
        reservation-cost) expected=124 ;;
        *) expected=42 ;;
    esac
    actual=$("$ava" eval "$path")
    if [ "$actual" != "$expected" ]; then
        echo "$path returned $actual, expected $expected" >&2
        exit 1
    fi
    "$ava" build "$path" "$work/$name"
    if "$native"; then
        chmod +x "$work/$name"
        status=0
        "$work/$name" || status=$?
        test "$status" = "$((expected % 256))" || { echo "$name exited with $status" >&2; exit 1; }
    fi
done
rejections=0
for path in "$dir"/errors/*.ava; do
    case $(basename "$path" .ava) in
        heap-peek) message="cannot write through a shared reference" ;;
        extent-mismatch) message="expected length 3usize, found 2usize" ;;
        inline-reset) message="access would invalidate" ;;
        stack-middle) message="unknown field 'insert'" ;;
        pending|later-key) message="write could invalidate a pending indexed location" ;;
        adapter) message="owner access conflicts with a live borrow" ;;
        destination) message="cannot infer type argument" ;;
        wrong-error) message="the propagated error type" ;;
        no-loans) message="does not satisfy 'Storable'" ;;
        key-write) message="cannot write through a shared reference" ;;
        ambiguous-result) message="ambiguous returned loan origin" ;;
        hidden-result|propagated-loan) message="cannot return a loan of local storage" ;;
        wrong-source) message="must come from the receiver" ;;
        grow-borrowed|live-slice|same-place|window) message="owner access conflicts with a live borrow" ;;
        hole) message="taking an indexed element requires Copy" ;;
        advance) message="owner access conflicts with a live borrow" ;;
        walk-clear|temporary-walk) message="access conflicts with cursor traversal" ;;
        ambiguous) message="ambiguous trait method" ;;
        overlap) message="duplicate implementation" ;;
        claim) message="Storable is inferred" ;;
        append-move) message="used after being moved" ;;
        need-copy) message="requires Copy" ;;
        need-storage) message="does not satisfy 'Storable'" ;;
        result-bound) message="does not satisfy 'Copy'" ;;
        raw-loan) message="cannot create a checked borrow" ;;
        handle-escape) message="returned value depends on a local allocator" ;;
        handle-call) message="call may invalidate" ;;
        handle-*|grant-reset|nested-owner|element-reset|storage-reset|clear-*) message="access would invalidate" ;;
        *) echo "Missing expected diagnostic for $path" >&2; exit 1 ;;
    esac
    status=0
    "$ava" check "$path" >"$work/log" 2>&1 || status=$?
    if [ "$status" != 1 ] || ! grep -Fq "$message" "$work/log"; then
        echo "$path should fail with $message" >&2
        cat "$work/log" >&2
        exit 1
    fi
    rejections=$((rejections + 1))
done
echo "Collections passed with $rejections expected diagnostics. Native execution on this host = $native."
"$ava" bench "$dir/workload.ava" --check
AVA="$ava" sh "$dir/check-boundary.sh"
