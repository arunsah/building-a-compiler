#!/bin/sh
set -eu
ava=${AVA:-./ava}
dir=examples/host-files
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
native=false
if [ "$(uname -sm)" = 'Linux x86_64' ]; then native=true; fi
cc -std=c17 -pedantic -Wall -Wextra -Werror "$dir/tickets.c" -o "$d/tickets"
"$d/tickets"

run() {
    expected=$1; shift
    status=0
    "$@" >"$d/out" 2>"$d/err" || status=$?
    if [ "$status" != "$expected" ]; then
        echo "expected $expected, got $status for $*" >&2
        cat "$d/err" >&2
        exit 1
    fi
    cmp "$d/out" "$d/stdout"
    cmp "$d/err" "$d/stderr"
}
both() {
    run "$1" "$ava" run "$d/current.ava" -- "$d/input file"
    if "$native"; then run "$1" "$d/current" "$d/input file"; fi
}
build() {
    if test -f "$d/current"; then mv "$d/current" "$d/previous"; fi
    "$ava" build "$d/current.ava" "$d/current"
    chmod +x "$d/current"
}
: > "$d/stdout"
: > "$d/stderr"
for kind in none Arguments Context; do
    for result in int unit; do
        cp "$dir/total.ava" "$d/base"
        case "$kind" in
          none) cp "$d/base" "$d/app";;
          *) { echo "import \"std/process\" { $kind }"
               sed "s/main()/main(start: \\&$kind)/" "$d/base"; } > "$d/app";;
        esac
        args=
        case "$kind" in Arguments) args=start;; Context) args=start.args;; esac
        if [ -n "$args" ]; then
            sed "s/    total() catch/    if $args.len() != 1 { return 7 }\\
    total() catch/" "$d/app" > "$d/base"
        fi
        if [ "$result" = int ]; then
            cp "$d/base" "$d/current.ava"; build; both 42
        else
            { echo 'import "std/io"'
              sed 's/) -> i32 with (allocator/) -> void with (allocator/;s/return 7/return/;s/    total() catch _ { -1 }/    io.println(total() catch _ { -1 })/' "$d/base"
            } > "$d/current.ava"
            printf '42\n' > "$d/stdout"; build; both 0; : > "$d/stdout"
        fi
    done
done

echo 'struct AppAllocator { id: i32 }
fn main() -> void with (allocator: &mut AppAllocator) {}' > "$d/fake.ava"
if "$ava" check "$d/fake.ava" 2>"$d/err"; then exit 1; fi
grep -q 'main takes' "$d/err"

cp "$dir/words.ava" "$d/current.ava"
build
printf 'cannot read file\n' > "$d/stderr"; both 2
: > "$d/stderr"
: > "$d/input file"; both 0
printf 'red blue red green blue' > "$d/input file"
printf 'blue 2\nred 2\ngreen 1\n' > "$d/stdout"; both 0
printf '\n' >> "$d/input file"; both 0
printf 'café\tcafé\nA \r\nAa' > "$d/input file"
printf 'café 2\nA 1\nAa 1\n' > "$d/stdout"; both 0
: > "$d/stdout"
printf '\303' > "$d/input file"
printf 'invalid text\n' > "$d/stderr"; both 3
dd if=/dev/zero of="$d/input file" bs=65537 count=1 2>/dev/null
printf 'input too long\n' > "$d/stderr"; both 5
sed 's/AppAllocator, Allocator/AppAllocator, Allocator, Arena/;s/    report(content.as_str())/    var bytes: [8]u8 = 0\
    var arena = Arena.new(bytes)\
    report(content.as_str()) with (allocator = arena)/' "$dir/words.ava" > "$d/current.ava"
build
: > "$d/stderr"; printf red > "$d/input file"; both 4
echo "PASS six entry forms, tickets, words and explicit exhaustion (native $native)"
