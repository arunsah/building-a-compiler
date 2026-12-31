#!/bin/sh
set -eu
ava=${AVA:-./ava}
d=examples/process/views
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
reject() {
    reason=$1; shift
    result=0
    "$@" >"$t/log" 2>&1 || result=$?
    if [ "$result" != 1 ] || ! grep -F "$reason" "$t/log"; then cat "$t/log"; exit 1; fi
}
native() {
    if [ "$(uname -sm)" = 'Linux x86_64' ]; then
        chmod +x "$1"
        result=0
        "$1" || result=$?
        test "$result" = 42
    fi
}
for src in "$d"/*.ava examples/sharing/returned-view.ava; do
    if [ "$src" = "$d/provider.ava" ]; then continue; fi
    test "$("$ava" eval "$src")" = 42
    "$ava" build "$src" "$t/${src##*/}.out"
    native "$t/${src##*/}.out"
done
for src in "$d"/errors/*.ava; do
    case "$src" in
        */index.ava|*/get.ava|*/argument.ava) reason="pending borrowed result" ;;
        */local.ava|*/owner.ava) reason='loan of local storage' ;;
        */ambiguous.ava) reason='ambiguous returned loan origin' ;;
        *) reason='cannot return a local view descriptor' ;;
    esac
    reject "$reason" "$ava" check "$src"
done
sed 's/let score/data[5] = 99; let score/' "$d/indirect.ava" > "$t/live.ava"
reject 'live borrow' "$ava" check "$t/live.ava"
cp "$d/client.ava.inc" "$t/main.ava"
"$ava" emit obj "$d/provider.ava" "$t/relay.o" --as-library --module acme.relay
grep -F 'format=13' "$t/relay.ava"
"$ava" emit obj "$t/main.ava" "$t/main.o"
"$ava" link "$t/main.o" "$t/relay.o" "$t/linked"
native "$t/linked"
echo 'pub fn keep(input: &[?]u8) -> usize { input.len() }' > "$t/scalar.ava"
"$ava" emit obj "$t/scalar.ava" "$t/other.o" --as-library --module acme.relay
grep -F 'format=9 ' "$t/other.ava"
reject 'keep' "$ava" link "$t/main.o" "$t/other.o" "$t/bad"
