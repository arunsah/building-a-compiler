#!/bin/sh
# Run only on the trusted companion checkout. All outputs belong to this run.
set -eu
ava=${AVA:-./ava}
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
p=examples/documentation/page.md
main=tools/avadoc/main.ava
"$ava" build "$main" "$t/avadoc"
chmod +x "$t/avadoc"
doc() {
    if test "$(uname -sm)" = 'Linux x86_64'; then "$t/avadoc" "$@"
    else "$ava" run "$main" -- "$@"; fi
}
reject() {
    rc=0
    doc "$@" >"$t/out" 2>"$t/err" || rc=$?
    if test "$rc" != 1 || ! test -s "$t/err"; then cat "$t/out" "$t/err"; echo "unexpected status $rc" >&2; exit 1; fi
    head -1 "$t/err"
}
test "$("$ava" run "$main" -- check "$p")" = '3 classified'
doc test "$p" --compiler "$ava" -o "$t/run"
test ! -e "$t/run"
awk '{printf "%s\r\n",$0}' "$p" >"$t/crlf"
doc test "$t/crlf" --compiler "$ava" -o "$t/run"
sed 's/6 \* 7/6 * 8/' "$p" >"$t/bad"
reject test "$t/bad" --compiler "$ava" -o "$t/run"
grep -q 'shape/area failed' "$t/err"
sed 's/^42$/43/' "$p" >"$t/bad"
reject test "$t/bad" --compiler "$ava" -o "$t/run"
sed 's/n += 1/missing()/' "$p" >"$t/bad"
reject test "$t/bad" --compiler "$ava" -o "$t/run"
grep -q 'let/change failed' "$t/err"
for change in 's/let\/change/shape\/area/' 's/#area/#gone/' 's/shape\/area/..\/area/' '/ava: eval/d' 's/at=3:5/at=3:5 at=2:1/' 's/^`````$//' ; do
    sed "$change" "$p" > "$t/bad"
    reject extract "$t/bad" -o "$t/wrong"
    test ! -e "$t/wrong"
done
sed -e '/cannot assign to immutable/d' -e 's/n += 1/missing()/' "$p" >"$t/bad"
reject test "$t/bad" --compiler "$ava" -o "$t/run"
sed 's/at=3:5/at=abc:-1/' "$p" >"$t/bad"
reject check "$t/bad"
{ echo "## Area"; sed '/^## Area/d' "$p"; } >"$t/bad"
reject guide "$t/bad" -o "$t/wrong"
test ! -e "$t/wrong"
head -n 15 "$p" >"$t/bad"
reject check "$t/bad"
printf '# empty\n' >"$t/bad"
reject check "$t/bad"
reject test "$p" --compiler "$t/missing" -o "$t/run"
reject test "$p" --id missing -o "$t/run"
sed 's/@modules\/math/@modules\/gone/' README.md > "$t/lost"
reject extract "$t/lost" -o "$t/wrong"
test ! -e "$t/wrong"
sed -e 's/^blue 2$/other 2/' -e 's/^red 2$/blue 2/' -e 's/^other 2$/red 2/' README.md >"$t/ties"
reject test "$t/ties" --id apps/words --compiler "$ava" -o "$t/run"
grep -q 'apps/words failed' "$t/err"
doc guide README.md -o "$t/Ava.md"
doc guide README.md -o "$t/B.md"
cmp "$t/Ava.md" "$t/B.md"
reject guide README.md -o "$t/Ava.md"
test "$(doc check "$t/Ava.md")" = '200 classified'
doc extract "$t/Ava.md" -o "$t/one" --include-errors
doc extract README.md -o "$t/two" --include-errors
test "$(wc -l <"$t/two/index.txt" | tr -d ' ')" = 195
# A reader can copy a collection example alone, without the surrounding page.
for id in collections.readings collections.inventory apps.route apps.image numeric.scores; do
    "$ava" run "$t/one/$id/answer.ava" > "$t/observed"
    cmp "$t/one/$id/expected.txt" "$t/observed"
done
# Equal expected bytes need not mean the same observation.
cmp "$t/two/start.wide-status/expected.txt" "$t/two/io.buffering/expected.txt"
test "$(sed -n '2p' "$t/two/start.wide-status/case.txt")" = '**Exit status**'
test "$(sed -n '2p' "$t/two/io.buffering/case.txt")" = '**Output**'
test "$(sed -n '2p' "$t/two/io.error/case.txt")" = '**Standard error**'
: > "$t/empty"
"$ava" run "$t/two/apps.words/answer.ava" -- "$t/empty" >"$t/words"
test ! -s "$t/words"
# Export omits the repository introduction. Only the source line numbers change.
sed 's/ line [0-9]*$//' "$t/one/index.txt" >"$t/first"
sed 's/ line [0-9]*$//' "$t/two/index.txt" >"$t/second"
cmp "$t/first" "$t/second"
for f in "$t/one"/*/*; do cmp "$f" "$t/two/${f#"$t/one/"}"; done
test "$("$ava" eval "$t/two/start.answer/answer.ava")" = 42
sed 's/return 42/return 48/' "$t/one/start.answer/answer.ava" > "$t/edited"
cp "$t/edited" "$t/one/start.answer/answer.ava"
reject extract README.md -o "$t/one" --id start/answer
test "$("$ava" eval "$t/one/start.answer/answer.ava")" = 48
test "$("$ava" eval "$t/two/modules.add/answer.ava")" = 42
doc test README.md --compiler "$ava" -o "$t/run"
test ! -e "$t/run"
echo 'documentation checks passed'
