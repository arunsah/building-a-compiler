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
stream console examples/formatting/console.ava 0 '\nA  B42 true 😀\n' 'XY\n\n'
stream order examples/formatting/order.ava 3 '1 2 3\n' ''
for flag in empty line; do
    fn=eprint
    if [ "$flag" = line ]; then fn=eprintln; fi
    printf 'import "std/io"\nfn main() -> i32 { io.%s()\n 42 }\n' "$fn" >"$d/input.ava"
    "$ava" build "$d/input.ava" "$d/$flag"
    if "$native"; then
        chmod +x "$d/$flag"
        code=0
        "$d/$flag" 2>&- || code=$?
        if [ "$flag" = line ]; then test "$code" = 1; else test "$code" = 42; fi
    fi
done
echo "ok — console (native execution $native)"
stream saved examples/formatting/saved.ava 0 'count = 10\ncount = 10\ncount = 12\n{"count": 12}\n\ntitle\n  one\n  two\ncount = 12\n\n' ''
stream capture examples/formatting/capture.ava 42 '21 + 21 = 42\n21 + 21 = 42\n' ''
stream debug examples/formatting/debug.ava 0 '[22, 40) Span { start: 22, end: 40 }\nEvent.Seen(Span { start: 22, end: 40 }) Event.Idle Event.Count { n: 42 }\nRow { data: "A\\n\\"😀", password: <hidden> }\n' ''
