#!/bin/sh
# Run in the companion root with the matching compiler and lib directory.
set -eu
ava=${AVA:-./ava}
dir=examples/providers
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
native=false
if [ "$(uname -sm)" = "Linux x86_64" ]; then native=true; fi

reject() {
    expected=$1
    shift
    status=0
    "$ava" "$@" > "$work/log" 2>&1 || status=$?
    if [ "$status" != 1 ] || ! grep -Fq "$expected" "$work/log"; then
        echo "Expected $expected from $*" >&2
        cat "$work/log" >&2
        exit 1
    fi
}

"$ava" test "$dir"
for file in "$dir"/errors/*.ava; do
    case $(basename "$file") in
        escape.ava) reason='returned value depends on a local allocator' ;;
        *) reason='access would invalidate a live allocation or its backing storage' ;;
    esac
    reject "$reason" check "$file"
done

for name in forward scratch trace scanner; do
    test "$("$ava" eval "$dir/$name.ava")" = 42
done
reject 'Linux system calls require native execution' run "$dir/pages.ava"
code=0
"$ava" run "$dir/report.ava" > "$work/guest.out" 2> "$work/guest.err" || code=$?
test "$code" = 42

# Reuse the exact scanner with two page-backed entry paths.
sed '/^fn main()/,$d' "$dir/scanner.ava" > "$work/linux.ava"
cat "$dir/linux.inc" >> "$work/linux.ava"
for name in forward scratch trace scanner report pages linux; do
    src="$dir/$name.ava"
    if [ "$name" = linux ]; then src="$work/linux.ava"; fi
    "$ava" build "$src" "$work/$name"
    if "$native"; then
        chmod +x "$work/$name"
        code=0
        "$work/$name" > "$work/$name.out" 2> "$work/$name.err" || code=$?
        if [ "$code" != 42 ]; then
            echo "$name exited with $code" >&2
            cat "$work/$name.err" >&2
            exit 1
        fi
    fi
done
if "$native"; then
    cmp "$work/guest.out" "$work/report.out"
    cmp "$work/guest.err" "$work/report.err"
    printf '\064\053\062\000\001\000\000\000\052' > "$work/image"
    printf '\000%.0s' 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 >> "$work/image"
    cmp "$work/image" "$work/report.out"
    cat > "$work/expected" <<'TEXT'
live=0
failures=0
retirements=2
capacity=24
reserved=12
available=12
retained=11
gaps=1
peak_reserved=12
peak_live=?
generation=1
attempts=?
confirmed=?
missed=1
TEXT
    cmp "$work/expected" "$work/report.err"
fi

# Only the disposable test copy uses a one-byte stand-in for a successful
# mapping. No real OS request is issued on either scripted failure path.
cp "$ava" "$work/ava"
cp -R lib "$work/"
cp "$dir/script.inc" "$work/script.ava"
sed -e 's/let reply = unsafe { mapping.acquire(extent) }/let reply = -12i64/' \
    -e '/let reply = -12i64/i\
        if layout.bytes == 1 {\
            self.policy.live += 1\
            let data = grant(ptr.from_mut(self.empty), 1)\
            return Result.Ok(reservation(self.policy, data, layout, 16))\
        }
' -e 's/let r = unsafe { .*as \*Receipt) }/let r = Receipt { base = 0x11000, extent = 4096 }/' \
    -e 's/let status = unsafe { mapping.release(r.base, r.extent) }/let status = -22i64/' \
    lib/std/memory/memory.ava > "$work/lib/std/memory/memory.ava"

# Exercise the Ava body with the scripted provider on both hosts.
# A local name prevents substitution at the real service boundary.
sed 's/write_once/scripted_once/g' lib/std/io/handle.ava > "$work/lib/std/io/handle.ava"
# Keep the real write_all loop. Check the precise prefix and suffix passed
# to the scripted OS boundary. The two handles select the two quotas.
sed 's/unsafe { raw.syscall(numbers.WRITE, fd, p, count) }/unsafe { scripted_write(fd, p, count) }/' \
    lib/std/os/linux/x86_64/io.ava > "$work/lib/std/os/linux/x86_64/io.ava"
cat >> "$work/lib/std/os/linux/x86_64/io.ava" <<'AVA'

unsafe fn scripted_write(fd: i32, p: *u8, count: usize) -> i64 {
    if fd == 2 and count == 24 and unsafe { p[0] == 52 and p[1] == 43 } { return 2 }
    if count != 22 { return -22 }
    for i in 0usize..22usize {
        let expected = if i == 0 { 50u8 } else if i == 2 { 1u8 } else if i == 6 { 42u8 } else { 0u8 }
        if unsafe { p[i] != expected } { return -22 }
    }
    if fd == 2 { return -11 }
    22
}
AVA
"$work/ava" test "$work/script.ava"
test "$("$work/ava" eval "$work/script.ava")" = 42
echo "Provider checks passed. Native execution on this host = $native."
sh "$dir/check-boundary.sh"
