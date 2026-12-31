#!/bin/sh
set -eu
ava=${AVA:-./ava}
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
native=false
if [ "$(uname -s)-$(uname -m)" = Linux-x86_64 ]; then native=true; fi
stream() {
    name=$1
    "$ava" build "$2" "$d/$name"
    if "$native"; then
        chmod +x "$d/$name"
        code=0
        "$d/$name" >"$d/out" 2>"$d/err" || code=$?
        if [ "$code" -ne "$3" ]; then cat "$d/err"; echo "$name exited with $code"; exit 1; fi
        printf '%b' "$4" >"$d/stdout"
        printf '%b' "$5" >"$d/stderr"
        cmp "$d/stdout" "$d/out"
        cmp "$d/stderr" "$d/err"
    fi
}
for n in growth clone utf8 failed borrow collection; do
    file="examples/strings/$n.ava"
    test "$("$ava" eval "$file")" = 42
    stream "$n" "$file" 42 '' ''
done
"$ava" test examples/strings/utf8.ava
stream snapshot examples/strings/snapshot.ava 42 'sum = 42\nsum = 42\nsum = 42\nsum = 42\n' '...'
src=examples/strings/report.ava
stream report "$src" 0 '21 + 21 = 42\n' 'first repeat at bytes 0 and 5\n'
cp examples/text/report.ava "$d/analyse.ava"
sed 's|../text/report.ava|./analyse.ava|;s/"21 + 2", "1"/"19 + 2", "3"/' "$src" >"$d/other.ava"
stream other "$d/other.ava" 0 '19 + 23 = 42\n' ''
sed 's|../text/report.ava|./analyse.ava|;s/io.println(text)/io.println(text); io.println(text)/' "$src" >"$d/two.ava"
stream two "$d/two.ava" 0 '21 + 21 = 42\n21 + 21 = 42\n' 'first repeat at bytes 0 and 5\n'
bad() {
    if "$ava" check "$d/input.ava" >"$d/log" 2>&1 || ! grep -Fq "$1" "$d/log"; then cat "$d/log"; exit 1; fi
}
sed 's/let a = view(text = name)/let a = view(text = name); name.clear()/' examples/strings/borrow.ava >"$d/input.ava"
bad 'live borrow'
sed 's/List\[StaticStr\]/List[str]/' examples/strings/collection.ava >"$d/input.ava"
bad 'Storable'
echo "ok — UTF-8, ownership, snapshots and both reports (native execution $native)"
if "$native"; then set -- cc; else set -- clang --target=x86_64-linux-gnu; fi
"$@" -O2 -ffreestanding -fno-pic -fno-stack-protector -c examples/strings/counted.c -o "$d/c.o"
"$ava" emit obj examples/strings/boundary.ava "$d/client.o"
"$ava" link "$d/client.o" "$d/c.o" "$d/boundary"
if "$native"; then
    chmod +x "$d/boundary"
    code=0
    "$d/boundary" || code=$?
    test "$code" = 42
fi
cp examples/strings/escape.invalid "$d/input.ava"
bad 'cannot return a loan of local storage'
