#!/bin/sh
set -eu
ava=`pwd`/ava
if test -n "${AVA:-}"; then ava=$AVA; fi
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
observe() {
    expected=$1
    shift
    printf '%s\n' "$expected" >"$t/expected"
    "$ava" "$@" >"$t/output" 2>"$t/error" || { cat "$t/error"; exit 1; }
    test ! -s "$t/error" && cmp "$t/output" "$t/expected" || exit 1
}
reject() {
    expected=$1
    shift
    code=0
    "$ava" "$@" >"$t/output" 2>"$t/error" || code=$?
    test "$code" = 1 && test ! -s "$t/output" || exit 1
    grep -F "$expected" "$t/error"
}
observe 'u8 = 4' eval --type '250u8 + 10'
observe 'u16 = 260' eval --type '250u8.wide_add(10)'
observe 'u8 = 255' eval --type '250u8.saturating_add(10)'
observe 'Result[u8, ArithmeticError] = Result.Err(ArithmeticError.Overflow)' eval --type '250u8.checked_add(10)'
observe 'f32 = 3.0' eval --type '1.5 * 2.0'
observe '1267650600228229401496703205376' eval '1u128 << 100'
observe 'Option[i32] = Option.Some(42)' eval --type 'Option.Some(42)'
observe 'Option.None' eval 'Option[i32].None'
reject 'cannot infer' eval 'Option.None'
observe 'void = ()' eval --type '()'
observe 'bool = true' eval --type '1 < 2'
observe 'str = "two words"' eval --type '"two words"'
observe '[2, 2]i32 = [[1, 2], [3, 4]]' eval --type '[[1, 2], [3, 4]]'
observe '[2]usize = [2, 2]' eval --type '[[1, 2], [3, 4]].shape()'
observe 'usize = 2' eval --type '[[1, 2], [3, 4]].len()'
reject '<expr>:1:18:' check --type '{ let x = 7; x + unknown }'
reject '<expr>:1:18:' check --type '{ let Δ = 7; Δ + unknown }'
reject '<expr>:1:15: compile-time error: zero divisor' check --type '{ let bad: [1 / 0]u8 = 0; bad.len() }'
observe '[[9, 11], [5, 7], [1, 3]]
([2]usize, [2]isize) = ([3, 2], [-16, 8])' eval --type '{
    let m = [[1, 2, 3, 4], [5, 6, 7, 8], [9, 10, 11, 12]]
    let v = &m[.., ..].reversed(axis = 0).step_by(2, axis = 1)
    io.println(matrix(v))
    (v.shape(), v.byte_strides())
}'
view='{ let m = [[1, 2], [3, 4]]; &m[.., ..].reversed(axis = 0) }'
observe '&[?, ?]i32' check --type "$view"
reject 'fixed-size element' eval "$view"
observe '-42' eval --expr '-42'
reject '<expr>:1:5:' eval '1 + unknown'
reject '<expr>:1:5:' check --type '1 + Δ'
reject '<expr>:2:3:' eval '1 +
  unknown'
reject 'expected an expression' eval ''
reject 'one complete expression' eval '1 2'
reject 'one complete expression' eval '1; 2'
reject 'conflicting' eval --expr --file 42
reject 'unknown name' eval --expr 'object.ava'
reject 'no-such-file.ava' eval "$t/no-such-file.ava"
printf 'fn main() -> i32 { 42 }\n' > "$t/a file.txt"
observe 42 eval --file "$t/a file.txt"
observe 'i32' check --type '1 / 0'
reject 'zero divisor' eval --type '1 / 0'
observe 'i32 = 42' eval --type '```
This is a comment.
```
42'
reject '<expr>:1:1:' check --type main
observe 'fn(i32) -> i32' check --type 'fn(x: i32) -> i32 { x }'
reject "<expr>:1:1: error: type 'fn(i32) -> i32' does not satisfy 'Debug'" eval 'fn(x: i32) -> i32 { x }'
observe 'i32' check --type '{ io.println(42); 42 }'
observe 'i32 = 42' eval --type '{ var n = 40; n += 2; n }'
reject 'unknown name' eval n
reject 'instead of return' eval '{ return; 42 }'
observe 'once
i32 = 42' eval --type '{ io.print("once"); 42 }'
observe 'i32' check --type examples/evaluation/report.ava
observe 'one write
i32 = 42' eval --type examples/evaluation/report.ava --profile "$t/count"
grep -q '^result 42$' "$t/count"
observe '2' eval examples/execution/arguments.ava -- 'two words' ''
echo 'expression and file checks passed'
