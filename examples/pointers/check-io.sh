#!/bin/sh
# Lesson 36, Sections 14–17. Run from the companion root with ./ava built.
set -eu
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
io=examples/pointers/io
native=false
if [ "$(uname -sm)" = "Linux x86_64" ]; then native=true; fi

reject() {
    message=$1
    shift
    status=0
    ./ava "$@" > "$work/log" 2>&1 || status=$?
    if [ "$status" != 1 ] || ! grep -Fq "$message" "$work/log"; then
        echo "Expected '$message' from ava $*" >&2
        cat "$work/log" >&2
        exit 1
    fi
}

./ava test "$io"
test "$(./ava eval "$io/probe.ava")" = 42
test "$(./ava eval "$io/scanner.ava")" = 6
sed 's/decode(buffer\[\.\.3\])/decode(buffer[..])/' "$io/scanner.ava" > "$work/spare.ava"
test "$(./ava eval "$work/spare.ava")" = 15
printf '4+2' > "$work/sample"
./ava run "$io/once.ava" < "$work/sample" > "$work/copy"
cmp "$work/sample" "$work/copy"

# Give a temporary copy of the real methods a scripted source and sink.
# Only the two calls to Linux change. Retain the decoder and completion loops.
{
    echo 'import "std/testing" { assert_eq, TestContext }'
    sed -e '/pub fn .*self,/s/Error] {/Error] with (script: \&mut Script) {/' \
        -e '/^fn .*_once(/s/i64 {/i64 with (script: \&mut Script) {/' \
        -e 's/linux.read(/scripted_read(/' -e 's/linux.write(/scripted_write(/' lib/std/io/handle.ava
    cat <<'AVA'

pub struct Script {
    replies: [4]i64,
    calls: usize = 0,
    seen: [4]usize = [0,0,0,0],
    bytes: [4]u8 = [0,0,0,0],
    cursor: usize = 0,
}

fn reply(count: usize) -> i64 with (script: &mut Script) {
    let i = script.calls
    script.seen[i] = count
    script.calls += 1
    let n = script.replies[i]
    if n > 0 and (n as usize) > count { return -22 }
    n
}

// The scripted transfers share the same pointer contract as Linux.
unsafe fn scripted_read(fd: i32, p: *mut u8, count: usize) -> i64 with (script: &mut Script) {
    let n = reply(count)
    if n > 0 {
        for i in 0..(n as usize) {
            unsafe { p[i] = script.bytes[script.cursor + i] }
        }
        script.cursor += n as usize
    }
    n
}

unsafe fn scripted_write(fd: i32, p: *u8, count: usize) -> i64 with (script: &mut Script) {
    let n = reply(count)
    if n > 0 {
        for i in 0..(n as usize) {
            script.bytes[script.cursor + i] = unsafe { p[i] }
        }
        script.cursor += n as usize
    }
    n
}

fn try_read(middle: u8) -> void with (runner: TestContext) {
    var s = Script { replies = [2,-11,1,0], bytes = [52,middle,50,0] }
    var buf: [4]u8 = 57
    let first = Handle.STDIN.read_exact(buf) with (script = &mut s)
    assert_eq(first, Result.Err(Error { kind = ErrorKind.WouldBlock, transferred = 2 }))
    assert_eq(buf, [52,middle,57,57])
    assert_eq(s.calls, 2usize)
    let second = Handle.STDIN.read_exact(buf[2..]) with (script = &mut s)
    assert_eq(second, Result.Err(Error { kind = ErrorKind.UnexpectedEof, transferred = 1 }))
    assert_eq(s.seen, [4,2,2,1])
    assert_eq(s.cursor, 3usize)
    assert_eq(buf, [52,middle,50,57])
}

test "two bytes then one, with an untouched tail" { try_read(43) }
test "an embedded zero also counts" { try_read(0) }

test "a nonempty write returning zero stops after the accepted prefix" {
    let data: [3]u8 = [52,43,50]
    var s = Script { replies = [1,0,2,0] }
    let result = Handle.STDOUT.write_all(data) with (script = &mut s)
    assert_eq(result, Result.Err(Error { kind = ErrorKind.NoProgress, transferred = 1 }))
    assert_eq(s.calls, 2usize)
    assert_eq(s.seen, [3,2,0,0])
    assert_eq(s.bytes, [52,0,0,0])
}
AVA
    sed -e '/^import /d' -e '/^fn main/,$d' \
        -e '/^fn relay(/s/Error] {/Error] with (reader: \&mut Script, writer: \&mut Script) {/' \
        -e 's/input.read(p.data) catch/input.read(p.data) with (script = \&mut reader) catch/' \
        -e 's/output.write_all(p.data\[p.sent\.\.p.used\]) catch/output.write_all(p.data[p.sent..p.used]) with (script = \&mut writer) catch/' \
        "$io/relay.ava"
    cat <<'AVA'

// The test version forwards two independent streams to the unmodified loops.
fn resume(p: &mut Pending, src: &mut Script, dst: &mut Script) -> Result[Next, Error] {
    relay(Handle.STDIN, Handle.STDOUT, p) with (reader = &mut src, writer = &mut dst)
}

test "finish the suffix, pause on input and relay a zero byte" {
    var src = Script { replies = [3,-11,1,0], bytes = [52,43,50,0] }
    var dst = Script { replies = [1,-11,2,1] }
    var p = Pending {}
    assert_eq(resume(p, src, dst), Result.Ok(Next.Writable))
    assert_eq(p.data, [52,43,50,57])
    assert_eq((p.used, p.sent), (3usize,1usize))
    assert_eq((src.calls, dst.calls), (1usize,2usize))
    assert_eq(dst.cursor, 1usize)
    assert_eq(resume(p, src, dst), Result.Ok(Next.Readable))
    assert_eq((p.used, p.sent), (3usize,3usize))
    assert_eq((src.calls, dst.calls), (2usize,3usize))
    assert_eq(dst.cursor, 3usize)
    assert_eq(resume(p, src, dst), Result.Ok(Next.End))
    assert_eq((p.used, p.sent), (0usize,0usize))
    assert_eq((src.calls, dst.calls), (4usize,4usize))
    assert_eq(dst.seen, [3,2,2,1])
    assert_eq(dst.cursor, 4usize)
    assert_eq(dst.bytes, [52,43,50,0])
}

test "a hard failure records the advance and stops" {
    var src = Script { replies = [4,0,0,0], bytes = [52,43,50,0] }
    var dst = Script { replies = [2,-11,1,-9] }
    var p = Pending {}
    assert_eq(resume(p, src, dst), Result.Ok(Next.Writable))
    assert_eq(resume(p, src, dst), Result.Err(Error { kind = ErrorKind.Os(9), transferred = 1 }))
    assert_eq(p.sent, 3usize)
    assert_eq(src.calls, 1usize)
    assert_eq(dst.cursor, 3usize)
}

test "interruptions do not consume a new input or duplicate output" {
    var src = Script { replies = [-4,3,0,0], bytes = [52,43,50,0] }
    var dst = Script { replies = [1,-4,2,0] }
    var p = Pending {}
    assert_eq(resume(p, src, dst), Result.Ok(Next.End))
    assert_eq(src.calls, 3usize)
    assert_eq(dst.seen, [3,2,2,0])
    assert_eq(dst.cursor, 3usize)
    assert_eq(dst.bytes, src.bytes)
}
AVA
} > "$work/scripted.ava"
./ava test "$work/scripted.ava"

# Automatic and explicit borrows of the same region lower identically.
sed 's/read(buffer)/read(\&mut buffer)/;s/write(buffer/write(\&buffer/' "$io/once.ava" > "$work/markers.ava"
./ava show ir "$io/once.ava" > "$work/once.ir"
./ava show ir "$work/markers.ava" > "$work/markers.ir"
cmp "$work/once.ir" "$work/markers.ir"
sed 's/var buffer/let buffer/' "$io/once.ava" > "$work/immutable.ava"
reject 'cannot borrow an immutable binding exclusively' check "$work/immutable.ava"

# Import the public interface with its private fd, then link against the object.
./ava emit obj lib/std/io/handle.ava "$work/io.o" --as-library --module ava.std.io
grep -Fq 'format=9 ' "$work/io.ava"
printf '%s\n' 'import "std/io" { Handle }' 'fn main() -> i32 { Handle.STDIN.fd }' > "$work/private.ava"
reject "private field 'fd'" check "$work/private.ava"
sed 's|"std/io"|"./io.ava"|' "$work/private.ava" > "$work/client.ava"
reject "private field 'fd'" check "$work/client.ava"
for name in once four relay; do
    sed 's|"std/io"|"./io.ava"|' "$io/$name.ava" > "$work/$name.ava"
    ./ava build "$io/$name.ava" "$work/$name"
    ./ava build "$work/$name.ava" "$work/io.o" "$work/io-$name"
done
reject 'external call requires native execution' run "$work/once.ava"

if "$native"; then
    set -- cc
else
    set -- clang --target=x86_64-linux-gnu
fi
"$@" -std=c17 -Wall -Wextra -Werror -pedantic -O2 -ffreestanding -fno-pic \
    -fno-stack-protector -c examples/pointers/c/compact.c -o "$work/compact.o"

# Export only the implementation above main. Compile the caller once.
for name in checked digits foreign; do
    mkdir "$work/$name-lib"
    sed -e '/^import "std\/io"/d' -e '/^import "std\/testing"/d' \
        -e '/^fn main/,$d' -e 's/^fn keep_digits/pub fn keep_digits/' \
        "$io/$name.ava" > "$work/$name-lib/filter.ava"
    ./ava emit obj "$work/$name-lib/filter.ava" "$work/$name-lib/api.o" \
        --as-library --module demo.filter
    cmp "$work/checked-lib/api.ava" "$work/$name-lib/api.ava"
    if [ "$name" = checked ]; then
        {
            echo 'import "std/io" { Handle }'
            echo 'import "./checked-lib/api.ava" { keep_digits }'
            sed -n '/^fn main/,/^}/p' "$io/digits.ava"
        } > "$work/filter.ava"
        ./ava emit obj "$work/filter.ava" "$work/filter.o"
    fi
    set --
    if [ "$name" = foreign ]; then set -- "$work/compact.o"; fi
    ./ava build "$io/$name.ava" "$@" "$work/$name"
    ./ava link "$work/filter.o" "$work/$name-lib/api.o" "$@" "$work/client-$name"
done

# Change exactly one count in each program.
sed 's/keep_digits(buffer\[\.\.used\])/keep_digits(buffer)/' "$io/digits.ava" > "$work/capacity.ava"
sed 's/write_all(buffer\[\.\.kept\])/write_all(buffer[..used])/' "$io/digits.ava" > "$work/occupied.ava"
./ava build "$work/capacity.ava" "$work/capacity"
./ava build "$work/occupied.ava" "$work/occupied"
echo 'View, scanner, borrowing and separate compilation checks passed.'

if "$native"; then
    cd "$work"
    # Use a file for the deliberately wrong filters to control read boundaries.
    check_bytes() {
        printf '%b' "$2" > input
        printf '%b' "$3" > expected
        chmod +x "$1"
        status=0
        "./$1" < input > actual 2> errors || status=$?
        test "$status" = "$4"
        test ! -s errors
        cmp expected actual
    }

    for prefix in '' io-; do
        check_bytes "${prefix}once" '4+2' '4+2' 0
        check_bytes "${prefix}four" '4+2' '' 13
        check_bytes "${prefix}four" '4+\00002' '4+\00002' 0
        check_bytes "${prefix}relay" 'ABCDEFGH\000JK' 'ABCDEFGH\000JK' 0
    done
    for name in checked digits foreign client-checked client-digits client-foreign; do
        check_bytes "$name" '' '' 0
        check_bytes "$name" '4+2' '42' 0
        check_bytes "$name" '----7' '7' 0
        check_bytes "$name" '123456789' '123456789' 0
        check_bytes "$name" '4\00002' '42' 0
        check_bytes "$name" '9+8-+7' '987' 0
    done
    check_bytes capacity '4+2' '429' 0
    check_bytes occupied '4+2' '422' 0
    check_bytes capacity '9+8-+7' '9878' 0
    check_bytes occupied '9+8-+7' '988-77' 0
    echo 'Byte-stream examples and both incorrect-length controls passed on Linux.'
fi
