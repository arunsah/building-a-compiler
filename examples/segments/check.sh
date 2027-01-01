#!/bin/sh
# Run from the companion root with the matching library.
set -eu
ava=${AVA:-./ava}
d=examples/segments
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
native=false
if [ "$(uname -sm)" = "Linux x86_64" ]; then native=true; fi
run() {
    expected=$1
    shift
    status=0
    "$@" >"$tmp/out" 2>"$tmp/err" || status=$?
    if [ "$status" != "$expected" ]; then
        echo "expected $expected, received $status for $*" >&2
        cat "$tmp/out" "$tmp/err" >&2
        exit 1
    fi
}
"$ava" test "$d"
for f in "$d"/errors/*.ava; do
    run 1 "$ava" check "$f"
    case "$f" in
        */escape.ava) grep -F 'returned value depends on a local allocator' "$tmp/err" ;;
        *) grep -F 'access would invalidate a live allocation or its backing storage' "$tmp/err" ;;
    esac
done
: >"$tmp/empty"
printf '24 16 2\n' >"$tmp/basic.expected"
printf 'iteration 1 weight 10.5 grants 3\niteration 1000 weight 21.0 grants 3\n' >"$tmp/epochs.expected"
for name in basic parser reuse pages epochs; do
    case "$name" in
        basic|epochs) expected=0; output="$tmp/$name.expected" ;;
        *) expected=42; output="$tmp/empty" ;;
    esac
    if [ "$name" != pages ]; then
        run "$expected" "$ava" run "$d/$name.ava"
        cmp "$output" "$tmp/out"
        test ! -s "$tmp/err"
    fi
    "$ava" build "$d/$name.ava" -o "$tmp/$name"
    if "$native"; then
        run "$expected" "$tmp/$name"
        cmp "$output" "$tmp/out"
        test ! -s "$tmp/err"
    fi
done

# Emulate a consumed grant reporting an error at each point in trim.
unset AVA_HOME AVA_LIB_ROOT
cp "$ava" "$tmp/ava"
cp -R lib "$tmp/"
position=0
for bytes in 48 56 72; do
    sed '/^fn retain(/a\
    if bytes == '"$bytes"' { return -22 }
' lib/std/memory/memory.ava >"$tmp/lib/std/memory/memory.ava"
    sed "s/POSITION/${position}usize/" "$d/trim.inc" >"$tmp/script.ava"
    run 42 "$tmp/ava" run "$tmp/script.ava"
    "$tmp/ava" build "$tmp/script.ava" -o "$tmp/script"
    if "$native"; then run 42 "$tmp/script"; fi
    position=$((position + 1))
done
echo "segment controls passed"
