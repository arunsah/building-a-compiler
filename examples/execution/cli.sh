#!/bin/sh
# Run from the companion root on macOS or Linux. Never write to the checkout.
set -eu
ava=${AVA:-"$PWD/ava"}
case "$ava" in /*) ;; *) ava="$PWD/$ava";; esac
lib=$PWD/lib
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
unset AVA_HOME AVA_LIB_ROOT
reject() {
    if "$@" >out 2>err; then echo "Unexpected success: $*" >&2; exit 1; fi
    test -s err
}
"$ava" test examples/testing/math --list >"$work/list"
test "$(wc -l <"$work/list" | tr -d ' ')" = 5
"$ava" bench examples/benchmarks/sequence.ava --check
cd "$work"
mkdir "some files"
cd "some files"
cat > hello.ava <<'EOF'
import "std/io"

fn main() {
    io.println("Hello", "world...", "1234", 4567, 3.141);
}
EOF
"$ava" --help >out
grep -q 'ava build hello.ava -o greeting' out
grep -q 'ava test examples/testing/math --list' out
for cmd in check run eval verify build link show emit test bench info; do
    "$ava" "$cmd" --help >out
    grep -q "ava $cmd" out
done
"$ava" --version >version
"$ava" eval >out
grep -F -f version out
grep -q 'host ' out
grep -q 'target .*x86_64-linux' out
"$ava" eval --info --type '6 * 7' >out 2>err
test "$(cat out)" = 'i32 = 42'
grep -q 'libraries ' err
reject "$ava" eval --type
test "$("$ava" run hello.ava)" = 'Hello world... 1234 4567 3.141'
mkdir -p prefix/bin
cp "$ava" prefix/bin/ava
reject prefix/bin/ava check hello.ava
ln -s "$lib" prefix/lib
prefix/bin/ava check hello.ava
AVA_HOME="$PWD/prefix" "$ava" info >out
grep -F "$PWD/prefix/lib" out
AVA_HOME="$PWD/prefix" "$ava" check hello.ava
AVA_HOME=missing AVA_LIB_ROOT="$lib" "$ava" check hello.ava
AVA_LIB_ROOT=missing "$ava" check hello.ava --lib-root "$lib"
reject env AVA_LIB_ROOT=missing "$ava" check hello.ava
AVA_HOME='' AVA_LIB_ROOT='' "$ava" check hello.ava
umask 027
"$ava" build hello.ava
test "$(LC_ALL=C ls -ld hello | cut -c1-10)" = '-rwxr-x---'
"$ava" build hello.ava -o greeting
cmp hello greeting
"$ava" build -o greeting hello.ava
"$ava" build hello.ava legacy
cmp legacy hello
"$ava" emit obj hello.ava hello.o
test ! -x hello.o
reject "$ava" emit obj hello.ava hello.o
"$ava" link hello.o -o linked
"$ava" link hello.o -o linked
cmp linked hello
cp hello.ava original
reject "$ava" build hello.ava -o hello.ava
cmp hello.ava original
reject "$ava" build hello.ava -o
reject "$ava" build hello.ava -o one -o two
reject "$ava" build hello.ava -o hello.o
reject "$ava" link hello.o -o hello.o
ln -s hello alias
reject "$ava" build hello.ava -o alias
cp hello.ava notes
reject "$ava" build hello.ava -o notes
cmp notes original
printf 'fn main(\n' > hello.ava
reject "$ava" build hello.ava
cmp hello greeting
sed 's/world/again/' original > hello.ava
"$ava" build hello.ava
if cmp -s hello greeting; then exit 1; fi
if test "$(uname -sm)" = 'Linux x86_64'; then
    test "$(./hello)" = 'Hello again... 1234 4567 3.141'
    test "$(./linked)" = 'Hello world... 1234 4567 3.141'
fi
cd ..
"$ava" build "some files/hello.ava"
test ! -e hello
test -z "$(find . -name '.ava-*' -print)"
echo 'command-line checks passed'
