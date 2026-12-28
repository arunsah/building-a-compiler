#!/bin/sh
# From the companion root. $2 must be a fresh directory for Linux programs.
set -eu
ava=${1:-./ava}
out=$2
mkdir -p "$out"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
d=examples/closures/c
cp "$d/capture.inc" "$tmp/capture.ava"
r=0
"$ava" check "$tmp/capture.ava" >"$tmp/log" 2>&1 || r=$?
test "$r" = 1
grep -F 'a C function address cannot carry captures' "$tmp/log"
for src in plain bridge; do
    driver=plain
    if [ "$src" = bridge ]; then driver=context; fi
    case "$(uname -s)-$(uname -m)" in
        Linux-x86_64) set -- cc ;;
        *) set -- clang --target=x86_64-linux-gnu ;;
    esac
    "$@" -std=c17 -Wall -Wextra -Werror -O2 -ffreestanding -fno-stack-protector -c "$d/$driver.c" -o "$tmp/$driver.o"
    "$ava" emit obj "$d/$src.ava" "$tmp/$src-ava.o"
    "$ava" link "$tmp/$src-ava.o" "$tmp/$driver.o" "$out/$src"
    chmod +x "$out/$src"
done
