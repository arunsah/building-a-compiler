#!/bin/sh
# Run at the companion root. AVA can select a separate compiler build.
set -eu
ava=${AVA:-./ava}
dir=examples/formatting
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

expect() {
    wanted=$1
    shift
    actual=$("$@")
    if [ "$actual" != "$wanted" ]; then
        printf '%s returned %s, expected %s\n' "$*" "$actual" "$wanted" >&2
        exit 1
    fi
}

reject() {
    wanted=$1
    shift
    status=0
    "$@" > "$work/log" 2>&1 || status=$?
    if [ "$status" -ne 1 ] || ! grep -Fq "$wanted" "$work/log"; then
        printf 'expected %s from %s\n' "$wanted" "$*" >&2
        cat "$work/log" >&2
        exit 1
    fi
}
native=false
if [ "$(uname -s)-$(uname -m)" = Linux-x86_64 ]; then native=true; fi
run_target() {
    if "$native"; then
        chmod +x "$1"
        status=0
        "$1" > "$work/out" 2> "$work/err" || status=$?
        if [ "$status" -ne "$2" ]; then
            echo "$1 exited with $status, expected $2" >&2
            cat "$work/err" >&2
            exit 1
        fi
    fi
}
run_example() {
    path="$dir/$1.ava"
    expect 42 "$ava" eval "$path"
    "$ava" build "$path" "$work/$1"
    run_target "$work/$1" 42
}
probe="$work/input.ava"
for name in display adapter siblings cleanup; do run_example "$name"; done
"$ava" test "$dir/display.ava"
cp "$dir/save.invalid" "$probe"
reject "does not satisfy 'Storable'" "$ava" check "$probe"
sed 's/let answer = read(preview(/let saved = preview(/;s/}))/})/;s/^    answer$/    read(saved)/' "$dir/adapter.ava" > "$probe"
reject 'cannot supply a saved loan' "$ava" check "$probe"
echo 'ok — scoped formatting and temporary arguments'
run_example packs
sed 's/T: Points\.\.\./T.../g;s/relay(10, true, 11)/relay()/;s/score(0, 10, -1, 400)/score()/' "$dir/packs.ava" >"$probe"
reject "points" "$ava" check "$probe"
sed 's/const for/for/' "$dir/packs.ava" >"$probe"
reject "use const for" "$ava" check "$probe"
sh "$dir/check-streams.sh"
run_example arity
run_example interrupted
cp "$dir/borrow.invalid" "$probe"
reject "cannot move 'owner' while it is borrowed" "$ava" check "$probe"
# A deliberate manual implementation for the same owner must conflict.
cp "$dir/debug.ava" "$probe"
cat >> "$probe" <<'AVA'
impl Debug for Span {
    fn inspect(self: &Self, out: &mut Formatter) -> Result[void, FormatError] { out.write("span") }
}
AVA
reject 'implementation' "$ava" check "$probe"
