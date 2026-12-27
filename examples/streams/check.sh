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
    answer=$("$ava" run "$file")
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
if "$ava" run "$dir/files.ava" > "$d/error" 2>&1; then exit 1; fi
grep -q 'requires native execution' "$d/error"
echo "ok — delivery, close, short reads and file boundaries (native $native)"
