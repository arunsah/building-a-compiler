#!/bin/sh
set -eu
ava=${AVA:-./ava}
d=examples/structural
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
cat >"$t/print.txt" <<'EOF'
[[1, 2], [3, 4]] (42, λ, true)
[[1, 2], [3, 4]] (42, "λ", true)
Option.Some(0) Option.None Result.Ok((42, true)) Result.Err(9) ()
EOF
printf '%s\n' '(Event.Hidden(<hidden>), Result.Ok(<hidden>))' '(Event.Hidden(<hidden>), Result.Ok(<hidden>))' >"$t/owner.txt"
for name in array pair pair2 points widths control owner print; do
    code=42
    case "$name" in print) code=0;; owner) ;; *) : >"$t/$name.txt";; esac
    rc=0
    "$ava" run "$d/$name.ava" > "$t/out" || rc=$?
    test "$rc" = "$code"
    cmp "$t/out" "$t/$name.txt"
    "$ava" build "$d/$name.ava" "$t/$name"
    if test "$(uname -sm)" = 'Linux x86_64'; then
        chmod +x "$t/$name"
        rc=0
        "$t/$name" > "$t/out" || rc=$?
        test "$rc" = "$code"
        cmp "$t/out" "$t/$name.txt"
    fi
done
"$ava" show calls "$d/widths.ava" > "$t/calls"
for n in 2 4 8; do grep '^module 0 ' "$t/calls" | grep -F "sum[${n}usize]"; done
sed -e '/^fn main/,$d' -e 's/^trait Points/pub trait Points/' "$d/points.ava" > "$t/lib.ava"
printf '%s\n' 'import "./lib.ava" { Points }' 'fn main() -> i32 { let v = ([19, 21], true); v.points() }' >"$t/client.ava"
test "$("$ava" eval "$t/client.ava")" = 42
reject() {
    if "$ava" check "$t/bad.ava" >"$t/out" 2>"$t/log"; then exit 1; fi
    grep -F "$1" "$t/log"
}
cat "$d/array.ava" > "$t/bad.ava"
echo 'impl Points for [3]i32 { fn points(self: &Self) -> i32 { 0 } }' >>"$t/bad.ava"
reject 'duplicate implementation'
grep -F 'first implementation' "$t/log"
cat "$t/client.ava" > "$t/bad.ava"
echo 'impl[A, B] Points for (A, B) { fn points(self: &Self) -> i32 { 1 } }' >>"$t/bad.ava"
reject 'defines neither the trait nor the target type'
printf '%s\n' 'fn main() -> i32 { let a = [2, 4]; const for x in a { return x }; 0 }' > "$t/bad.ava"
reject 'constant array'
sed 's/let flags = \[true, false\]/let flags = [1u8, 2u8]/' "$d/array.ava" > "$t/bad.ava"
reject 'unsatisfied conditions'
grep -F "requires 'u8' to implement 'Points'" "$t/log"
sed 's/out.write("<hidden>")/let take = self; out.write("<hidden>")/' "$d/owner.ava" > "$t/bad.ava"
reject 'requires Copy'
printf '%s\n' 'const W: [3]usize = [1, 1, 1]' 'fn main() -> i32 { var n = 0' > "$t/bad.ava"
for k in a b c d e f g h; do echo "const for $k in W {" >> "$t/bad.ava"; done
echo 'n += 1 } } } } } } } }; n }' >> "$t/bad.ava"
reject 'expansion budget exceeded'
printf '%s\n' 'fn sum(a: &(i32, i32)) -> i32 { var r = 0; { let a = (1, 2, 39); const for n in a { r += n } }; r }' 'fn main() -> i32 { let pair = (3, 4); sum(pair) }' > "$t/bad.ava"
reject 'shadowed by a local binding'
printf '%s\n' 'const EMPTY: [0]usize = []' 'fn main() -> i32 { let EMPTY = [42]; const for n in EMPTY {}; 0 }' > "$t/bad.ava"
reject 'shadowed by a local binding'
echo 'structural methods and traversals passed'
