#!/bin/sh
set -eu
ava=${AVA:-./ava}
d=examples/input
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
"$ava" test "$d/reader.ava"
test "$("$ava" eval "$d/reader.ava")" = 42
for f in stale value error; do
    status=0
    "$ava" check "$d/errors/$f.ava" >"$t/out" 2>&1 || status=$?
    test "$status" = 1
    if [ "$f" = stale ]; then grep -q 'live borrow' "$t/out"; else grep -q 'Storable' "$t/out"; fi
done
for app in prompt reader frequencies records file lines; do
    "$ava" build "$d/$app.ava" "$t/$app"
    chmod +x "$t/$app"
done
if [ "$(uname -sm)" != "Linux x86_64" ]; then echo 'Built input applications'; exit 0; fi
cp "$d/pipe.py" "$t/"
cd "$t"
python3 pipe.py
reject() {
    status=0
    "$@" >log 2>err || status=$?
    test "$status" = 1
}
status=0
./reader || status=$?
test "$status" = 42
test "$(printf '7 15 7' | ./frequencies)" = "$(printf '7 2\n15 1')"
printf '7 xyz' | reject ./frequencies
test ! -s log
test "$(printf 'name=Arun Sah score=32\nname=東京 score=42' | ./records)" = '東京 42'
status=0
printf 'name=sam\n' | ./records || status=$?
test "$status" = 3
status=0
printf 'name=sam score=42x\n' | ./records || status=$?
test "$status" = 4
printf 'apple\r\nb\napplication' >words
test "$(./file words)" = 2

unset LINES_PREFIX
mkdir reports empty none blank late bad restricted pipe
printf 'WARN café\r\nINFO ready\nWARN 東京' >sample
printf 'WARN café\nWARN 東京\n' >wanted
test "$(LINES_PREFIX='WARN ' ./lines reports <sample)" = 2
cmp wanted reports/matches.txt
reject ./lines reports <sample
grep -q 'No new report' err
cmp wanted reports/matches.txt
test "$(LINES_PREFIX='NO' ./lines none <sample)" = 0
test -f none/matches.txt
test ! -s none/matches.txt
test "$(./lines empty <sample)" = 3
test "$(LINES_PREFIX='' ./lines blank <sample)" = 3
cmp empty/matches.txt blank/matches.txt
printf 'match\n\377' | reject ./lines bad
grep -q 'UTF-8 at byte 6' err
head -c 4097 /dev/zero | tr '\000' a | reject ./lines bad
grep -q '4096 bytes at byte 0' err
test ! -e bad/matches.txt
LINES_PREFIX=$(printf '\377') reject ./lines bad <sample
grep -q 'LINES_PREFIX' err
test ! -e bad/matches.txt
# Fail after a successful installation when the count cannot be printed.
status=0
LINES_PREFIX='WARN ' ./lines late <sample >&- || status=$?
test "$status" = 1
cmp wanted late/matches.txt
# Allow one KiB, ignore the limit signal so the writer observes its error.
( trap '' XFSZ
  ulimit -f 1
  head -c 3000 /dev/zero | tr '\000' a | reject ./lines restricted
  grep -q 'No new report' err )
test ! -e restricted/matches.txt
cat sample | LINES_PREFIX='WARN ' ./lines pipe >count
test "$(cat count)" = 2
cmp wanted pipe/matches.txt
test -z "$(find . -name '.ava-output-*' -print)"
echo 'PASS streams, records, sorted frequencies and publication'
