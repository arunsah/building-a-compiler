#!/bin/sh
# Run from the companion root after building ./ava. The target is Linux x86-64.
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
regions=examples/pointers/regions
flat=examples/views/flat
foreign=examples/pointers/c
native=false
if [ "$(uname -s)" = Linux ] && [ "$(uname -m)" = x86_64 ]; then native=true; fi

reject() {
    message=$1
    shift
    status=0
    ./ava "$@" >"$tmp/log" 2>&1 || status=$?
    if [ "$status" != 1 ] || ! grep -Fq "$message" "$tmp/log"; then
        echo "Expected '$message' from ava $*" >&2
        cat "$tmp/log" >&2
        exit 1
    fi
}

execute() {
    if "$native"; then
        chmod +x "$tmp/program"
        code=0
        "$tmp/program" || code=$?
        if [ "$code" != "$(($1 % 256))" ]; then
            echo "Unexpected native status $code for $file" >&2
            exit 1
        fi
    fi
    rm "$tmp/program"
}

test "$(./ava eval examples/pointers/raw/increment.ava --no-prelude)" = 42
./ava check "$foreign/first.ava" --no-prelude
./ava test "$regions"
./ava test "$flat"
for pair in regions/sequences:24 regions/layout:42 regions/digits:42 regions/edges:42 \
    regions/grid:42 regions/extent:42 regions/markers:42 regions/generic:42 flat/plane:59 flat/variable:59 \
    flat/records:26 flat/planes:753 flat/quiz:172 flat/checked:42 flat/branches:42 \
    flat/iteration:42 flat/sum:42 flat/one:67 flat/units:6 flat/empty:0 flat/folded:59; do
    name=${pair%:*}
    expected=${pair#*:}
    case $name in
        flat/*) file=examples/views/$name.ava ;;
        *) file=examples/pointers/$name.ava ;;
    esac
    actual=$(./ava eval "$file")
    if [ "$actual" != "$expected" ]; then echo "$file gave $actual" >&2; exit 1; fi
    ./ava build "$file" "$tmp/program"
    execute "$expected"
done
reject "cannot return a pointer to local storage" check "$regions/errors/escape.ava"
reject "cannot make a shared reference exclusive" check "$regions/errors/shared.ava"
reject "no contextual arguments" check "$regions/errors/context.ava"
reject "outside exposed region" run "$regions/errors/extent.ava"
for name in unguarded recover other; do
    reject "cannot prove contiguous layout" check "$flat/errors/$name.ava"
done
reject "noncontiguous selection" check "$flat/errors/gap.ava"
reject "bind the selection" check "$flat/errors/changed.ava"
reject "owner access conflicts" check "$flat/errors/overlap.ava"
reject "unsupported C parameter type" check "$foreign/errors/record.ava"
for target in '*void' '*[4]u8' '*abi "c" fn(i32) -> i32'; do
    printf 'unsafe extern "c" fn foo(p: %s) -> void\nfn main() -> i32 { 0 }\n' "$target" > "$tmp/bad.ava"
    reject "unsupported C parameter type" check "$tmp/bad.ava"
done
reject "conflicting parameter type" check "$foreign/errors/conflict.ava"
reject "expected '*mut u8'" check "$foreign/errors/permission.ava"
reject "external call requires native execution" run "$foreign/filter.ava"
reject "external call requires native execution" run "$foreign/empty.ava"
sed 's/fn main()/fn filter()/' "$foreign/filter.ava" > "$tmp/fold.ava"
echo 'fn main() -> i32 { const answer = filter()
    answer }' >> "$tmp/fold.ava"
reject "compile-time error: external call requires native execution" check "$tmp/fold.ava"
test "$(./ava eval "$foreign/gap.ava")" = 42
test "$(./ava eval "$foreign/skip.ava")" = 42

cc -std=c17 -Wall -Wextra -Werror -pedantic -DCHECK_COMPACT "$foreign/compact.c" -o "$tmp/control"
"$tmp/control"
for unit in compact visit first; do
    if "$native"; then
        cc -O2 -ffreestanding -fno-pic -fno-stack-protector -c "$foreign/$unit.c" -o "$tmp/$unit.o"
    else
        clang --target=x86_64-linux-gnu -O2 -ffreestanding -fno-pic -fno-stack-protector \
            -c "$foreign/$unit.c" -o "$tmp/$unit.o"
    fi
done
for pair in filter:42 first:42 callback:42 compare:42 empty:42 gap:42 skip:42 twice:23 prefix:22; do
    name=${pair%:*}
    file=$foreign/$name.ava
    ./ava emit obj "$file" "$tmp/client.o"
    case $name in
        first) set -- "$tmp/first.o" ;;
        callback) set -- "$tmp/visit.o" ;;
        skip) set -- ;;
        *) set -- "$tmp/compact.o" ;;
    esac
    case $name in
        filter|gap) reject compact link "$tmp/client.o" "$tmp/missing" ;;
    esac
    ./ava link "$tmp/client.o" "$@" "$tmp/program"
    execute "${pair#*:}"
    rm "$tmp/client.o"
done
./ava emit obj "$foreign/callback.ava" "$tmp/lib.o" --as-library
if "$native"; then
    cc -std=c17 -Wall -Wextra -Werror -pedantic -no-pie -Wl,-z,noexecstack \
        "$foreign/host.c" "$tmp/lib.o" -o "$tmp/host"
    "$tmp/host"
    echo "Region checks passed, including Linux executable and C host runs."
else
    echo "Region checks passed. Linux executables linked only."
fi
