#!/bin/sh
# From the companion root. Keep application streams and process status separate.
set -eu
ava=${AVA:-./ava}
d=examples/execution
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
native=false
if [ "$(uname -sm)" = 'Linux x86_64' ]; then native=true; fi

observe() {
    expected=$1
    shift
    actual=0
    "$@" >"$t/out" 2>"$t/err" || actual=$?
    if [ "$actual" != "$expected" ] || [ -s "$t/err" ]; then
        cat "$t/err" >&2
        echo "$* exited $actual, expected $expected" >&2
        exit 1
    fi
}

try_entry() {
    name=$1 file=$2 value=$3
    shift 3
    number=$value
    if [ "$value" = '()' ]; then number=0; fi
    low=$((number & 255))
    observe "$low" "$ava" run "$file" --profile "$t/$name.run" -- "$@"
    test ! -s "$t/out"
    observe 0 "$ava" eval "$file" --profile "$t/$name.eval" -- "$@"
    printf '%s\n' "$value" >"$t/wanted"
    cmp "$t/wanted" "$t/out"
    grep -Fxq "result $number" "$t/$name.eval"
    cmp "$t/$name.run" "$t/$name.eval"
    "$ava" build "$file" "$t/$name"
    if "$native"; then
        chmod +x "$t/$name"
        observe "$low" "$t/$name" "$@"
        test ! -s "$t/out"
    fi
    echo "PASS $name   value $value   status $low"
}

try_entry answer examples/return-42.ava 42
try_entry wide "$d/wide.ava" 298
try_entry negative "$d/negative.ava" -1
for f in early explicit comment semi defer counter closure inferred provider; do
    try_entry "$f" "$d/$f.ava" 42
done
cmp "$t/early" "$t/explicit"
try_entry unit "$d/unit.ava" '()'
try_entry discard "$d/discard.ava" '()'
try_entry args "$d/arguments.ava" 4 '' 'two words' --profile λ
export AVA_EXPECT='two words'
try_entry context "$d/context.ava" '()' "$AVA_EXPECT"
grep -q ' launch_context_unit$' "$t/context.run"

# Cross three input forms with four result declarations.
for input in none arguments context; do
    case "$input" in
        none)      param='' ;;
        arguments) param='args: &process.Arguments' ;;
        context)   param='ctx: &process.Context' ;;
    esac
    for mode in i32 integer void empty; do
        case "$mode" in
            i32)     tail=' -> i32 { 42 }'; value=42 ;;
            integer) tail=' { return 42 }'; value=42 ;;
            void)    tail=' -> void { return }'; value='()' ;;
            empty)   tail=' {}'; value='()' ;;
        esac
        printf 'import "std/process"\nfn main(%s)%s\n' "$param" "$tail" >"$t/entry.ava"
        try_entry "$input-$mode" "$t/entry.ava" "$value"
    done
done
printf 'fn main() -> () { () }\n' >"$t/entry.ava"
try_entry parens "$t/entry.ava" '()'
printf 'fn main() -> i32 { 1 }\n' >"$t/entry.ava"
try_entry one "$t/entry.ava" 1
printf 'fn main() -> i32 { -2147483648 }\n' >"$t/entry.ava"
try_entry minimum "$t/entry.ava" -2147483648

reject() {
    error=$1 file=$2
    shift 2
    for verb in run eval; do
        code=0
        "$ava" "$verb" "$file" --profile "$t/failed" -- "$@" >"$t/out" 2>"$t/err" || code=$?
        if [ "$code" != 1 ] || [ -s "$t/out" ] || [ -e "$t/failed" ] ||
            ! grep -Fq "$error" "$t/err"; then
            cat "$t/err" >&2
            echo "Expected $error in $verb $file" >&2
            exit 1
        fi
    done
}
reject "expected 'i32' as the function result" "$d/errors/bad.ava"
reject "main must return 'i32' or unit, found 'bool'" "$d/errors/boolean.ava"
reject 'cannot return from defer' "$d/errors/cleanup.ava"
reject 'main needs an Ava body' "$d/errors/foreign.ava"
reject "without returning 'i32'" "$d/errors/integer.ava"
reject 'missing entry function' "$d/errors/missing.ava"
reject 'cannot supply this result' "$d/errors/mixed.ava"
reject 'one shared' "$d/errors/mutable.ava"
reject "expected 'Result[void, i32]'" "$d/errors/outcome.ava"
reject 'one shared' "$d/errors/unrelated.ava"
reject 'main must return' "$d/errors/unsupported.ava"
reject 'zero divisor' examples/profiles/fault.ava
reject 'zero divisor' "$d/context.ava" wrong
printf 'PASS entry diagnostics, runtime errors and profile cleanup (native execution %s)\n' "$native"
