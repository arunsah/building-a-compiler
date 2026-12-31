#!/bin/sh
set -eu
ava=${AVA:-./ava}
dir=examples/streams
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
native=false
if [ "$(uname -s)-$(uname -m)" = Linux-x86_64 ]; then native=true; fi
for test in progress quota refusal short
do
    file="$dir/$test.ava"
    answer=$("$ava" eval "$file")
    if [ "$answer" != 42 ]; then echo "wrong answer $answer in $test"; exit 1; fi
    "$ava" build "$file" "$d/$test"
    if "$native"; then
        chmod +x "$d/$test"
        code=0
        "$d/$test" || code=$?
        if [ "$code" != 42 ]; then echo "$test exited with $code"; exit 1; fi
    fi
done
"$ava" test "$dir/quota.ava"
"$ava" test lib/std/fs/fs.ava
"$ava" build "$dir/files.ava" "$d/files"
if "$native"; then
    (
        cd "$d"
        chmod +x files
        printf 'caf\303\251' > café.txt
        printf 'A\000BCDEF\303' > binary
        ./files >out 2>err || { code=$?; cat err; echo "file example exited $code"; exit 1; }
        test ! -s out && test ! -s err
        cmp binary copy
        code=0
        ./files >out 2>err || code=$?
        test "$code" = 11
        cmp binary copy
    )
fi
# Run an isolated copy of the same File implementation. Actually close the
# descriptor, record one marker per attempt and then report an injected EIO.
sed 's/linux.close(/observed_close(/g;s/{ Allocator, AllocError, Buffer }/{ Allocator, AllocError, Buffer, Arena }/' lib/std/fs/fs.ava > "$d/observe.ava"
cat >> "$d/observe.ava" <<'AVA'

unsafe fn observed_close(fd: i32) -> i64 {
    let _ = unsafe { linux.close(fd) }
    let _ = Handle.STDERR.write_all(".".as_bytes())
    -5
}

fn abandon() -> i32 {
    let file = File.open_read("binary") catch _ { return 1 }
    0
}

fn main() -> i32 {
    let file = File.open_read("binary") catch _ { return 1 }
    if file.close() != Result.Err(5) { return 2 }
    if abandon() != 0 { return 3 }
    var storage: [32]u8 = 0
    var arena = Arena.new(storage)
    match read_bytes("binary", 1) with (allocator = arena) {
        Result.Err(e) -> {
            if e.cause != Problem.Limit(1) or e.close_error != Option.Some(5) { return 4 }
        },
        Result.Ok(_) -> { return 5 },
    }
    match read_bytes("binary", 8) with (allocator = arena) {
        Result.Err(e) -> {
            if e.cause != Problem.Close(5) or e.close_error.is_some() { return 6 }
        },
        Result.Ok(_) -> { return 7 },
    }
    0
}
AVA
"$ava" build "$d/observe.ava" "$d/observe"
if "$native"; then
    (
        cd "$d"
        chmod +x observe
        ./observe >out 2>err
        test ! -s out
        printf '....' >marks
        cmp marks err
    )
fi

bad() {
    if "$ava" check "$d/input.ava" > "$d/error" 2>&1 || ! grep -Fq "$1" "$d/error"; then
        cat "$d/error"
        exit 1
    fi
}
sed 's/        out.write("ABCDEF")/        storage[0] = 12; out.write("ABCDEF")/' "$dir/progress.ava" > "$d/input.ava"
bad 'live borrow'
sed 's/    output.close()/    input.close() catch _ { return 24 }; output.close()/' "$dir/files.ava" > "$d/input.ava"
bad 'moved'
cat > "$d/input.ava" <<'AVA'
import "std/fs" { File }
fn main() -> i32 {
    const ok = File.open_read("absent").is_ok()
    if ok { 1 } else { 0 }
}
AVA
bad 'compile-time error'
case "$ava" in /*) ;; *) ava="$PWD/$ava";; esac
dir="$PWD/$dir"
mkdir "$d/guest"
(
    cd "$d/guest"
    printf 'caf\303\251' > café.txt
    printf 'A\000BCDEF\303' > binary
    "$ava" run "$dir/files.ava"
    cmp binary copy
    code=0
    "$ava" run "$dir/files.ava" || code=$?
    test "$code" = 11
    "$ava" run "$d/observe.ava" >out 2>err
    test ! -s out
    printf '....' >marks
    cmp marks err
)
echo "ok — delivery, close, short reads and file boundaries (native $native)"
