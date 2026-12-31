#!/bin/sh
# From the companion root, select another build with AVA=/path/to/ava.
set -eu
ava=${AVA:-./ava}
dir=examples/process
"$ava" check examples/syscalls/pid.ava --no-prelude
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
native=false
if [ "$(uname -sm)" = 'Linux x86_64' ]; then native=true; fi
for file in "$dir"/*.ava; do
    stem=$(basename "$file" .ava)
    "$ava" build "$file" "$t/$stem"
    "$ava" emit obj "$file" "$t/$stem.o"
    "$ava" link "$t/$stem.o" "$t/$stem-linked"
    chmod +x "$t/$stem" "$t/$stem-linked"
done
expect() {
    stem=$1; want=$2; shift 2
    got=$("$ava" eval "$dir/$stem.ava" -- "$@")
    if [ "$got" != "$want" ]; then echo "$stem returned $got, expected $want" >&2; exit 1; fi
    if "$native"; then
        for exe in "$t/$stem" "$t/$stem-linked"; do
            status=0
            "$exe" "$@" >"$t/log" 2>&1 || status=$?
            if [ "$status" != "$((want & 255))" ] || [ -s "$t/log" ]; then
                cat "$t/log"; echo "$exe exited $status, expected $((want & 255))" >&2; exit 1
            fi
        done
    fi
    echo "PASS $stem $want"
}
unset LINES_PREFIX MISSING_47
export BAD=$(printf 'A\377')
expect inline 42 '*'
expect inline 0
expect inline -1 "$BAD"
expect argc 0
expect argc 4 --library -- --debug ''
expect score 42 source.ava 'two words' '' λ
expect score -4 source.ava 'two words' λ
expect raw 42 hi '' "$BAD" λ
expect argcount 3 apple banana application
LINES_PREFIX='' expect argcount 3 apple banana application
LINES_PREFIX=app expect argcount 2 apple banana application
LINES_PREFIX="$BAD" expect argcount -1 apple
LINES_PREFIX=app expect argcount -2 "$BAD"
MODEL=slow MODE=fast EMPTY='' LABEL='a=b' expect environment 42
if "$native"; then
    cc -std=c17 -Wall -Wextra -Werror "$dir/environment.c" -o "$t/fixture"
    status=0
    "$t/fixture" "$t/environment" || status=$?
    test "$status" = 42
fi
reject() {
    message=$1
    printf '%s\n' 'import "std/process"' "$2" >"$t/reject.ava"
    status=0
    "$ava" check "$t/reject.ava" >"$t/log" 2>&1 || status=$?
    if [ "$status" != 1 ] || ! grep -Fq "$message" "$t/log"; then
        cat "$t/log"; echo "Expected $message in $2" >&2; exit 1
    fi
}
reject 'one shared' 'fn main(args: &mut process.Arguments) -> i32 { 0 }'
reject 'one shared' 'fn main(a: &process.Arguments, b: i32) -> i32 { b }'
reject 'one shared' 'struct Context { x: i32 }
fn main(ctx: &Context) -> i32 { ctx.x }'
reject 'one shared' 'fn main() -> i32 with (ctx: &process.Context) { 0 }'
reject 'main must be safe' 'unsafe fn main(args: &process.Arguments) -> i32 { 0 }'
reject 'main cannot be generic' 'fn main[T](args: &T) -> i32 { 0 }'
reject "main must return" 'fn main(ctx: &process.Context) -> usize { 0 }'
echo "Launch checks passed (Linux executables $native)"
