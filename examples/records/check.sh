#!/bin/sh
# Run from the companion root. Keep every output in one private directory.
set -eu
ava=./ava
cc=cc
src=examples/records
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
test "$("$ava" eval "$src/point.ava")" = 42
"$ava" test "$src/point.ava"
"$ava" test "$src/bridge.ava"
for example in point bridge pressure tail extra; do
    "$ava" emit obj "$src/$example.ava" "$tmp/$example.o" --as-library
    "$ava" show asm "$src/$example.ava" --as-library > "$tmp/$example.s"
done
grep -q 'movq xmm7, rax' "$tmp/pressure.s"
grep -q 'movq rax, xmm7' "$tmp/pressure.s"
grep -q 'mov ecx, 17' "$tmp/tail.s"
grep -q 'rep movsb' "$tmp/tail.s"
reject() {
    printf '%s\n' "$1" 'fn main() -> i32 { 42 }' > "$tmp/bad.ava"
    status=0
    "$ava" check "$tmp/bad.ava" > "$tmp/log" 2>&1 || status=$?
    if [ "$status" != 1 ] || ! grep -Fq "$2" "$tmp/log"; then
        cat "$tmp/bad.ava" "$tmp/log" >&2
        exit 1
    fi
}
reject 'struct Point { x: i32, y: i32 }
export "c" fn copy(p: Point) -> Point { p }' 'unsupported C parameter type'
reject 'struct Point { x: i32, y: i32 }
unsafe extern "c" fn make() -> Point' 'unsupported C result type'
reject '@repr("c") struct Empty {}' 'nonempty concrete C record'
reject 'unsafe extern "c" fn take(n: f128) -> void' 'unsupported C parameter type'
for field in bool '*f32' '*f64' '[2]i32' 'f16' 'bf16' f128 'fn() -> i32' 'Option[u8]'; do
    reject "@repr(\"c\") struct Bad { value: $field }" 'unsupported C record field'
done
reject '@repr("c") struct Count { n: i32 where n >= 0 }
@repr("c") struct Batch { count: Count }
unsafe extern "c" fn take(v: Batch) -> void' 'unsupported C parameter type'
reject 'struct Receiver { call: abi "c" fn(Count) -> void }
@repr("c") struct Count { n: i32 where n >= 0 }' 'C callback requires a copyable, unconstrained record'
reject '@repr("c") struct Count { n: i32 where n >= 0 }
struct Receiver { call: abi "c" fn(Count) -> void }' 'C callback requires a copyable, unconstrained record'
reject '@move_only @repr("c") struct Owner { id: i32 }
unsafe extern "c" fn take(v: Owner) -> void' 'unsupported C parameter type'
sed 's/v: Owner/v: *Owner/' "$tmp/bad.ava" > "$tmp/ptr.ava"
"$ava" check "$tmp/ptr.ava"
"$cc" -std=c17 -Wall -Wextra -Werror -pedantic -c "$src/control.c" -o "$tmp/control.o"
# The two small callers have their own main functions.
for name in point extra; do
    "$cc" -std=c17 -Wall -Wextra -Werror -pedantic -O2 -c "$src/$name.c" -o "$tmp/$name-c.o"
done
if [ "$(uname -sm)" = "Linux x86_64" ]; then
    for name in point extra; do
        "$cc" -no-pie "$tmp/$name-c.o" "$tmp/$name.o" -o "$tmp/$name"
        "$tmp/$name"
    done
    for opt in 0 2; do
        "$cc" -std=c17 -Wall -Wextra -Werror -pedantic -O"$opt" -no-pie "$src/control.c" \
            "$src/tail.S" "$tmp/point.o" "$tmp/bridge.o" "$tmp/pressure.o" "$tmp/tail.o" -o "$tmp/test"
        "$tmp/test"
    done
    "$cc" -no-pie "$tmp/control.o" "$src/tail.S" "$tmp/point.s" "$tmp/bridge.s" "$tmp/pressure.s" "$tmp/tail.s" -o "$tmp/assembly"
    "$tmp/assembly"
else
    echo 'Cross-emitted ELF objects. Run on Linux x86-64 for C execution.'
fi
