#!/bin/sh
# Lesson 36, Sections 11–13. Run from the companion root with ./ava built.
set -eu
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
c=examples/pointers/c
api=examples/pointers/interfaces
io=examples/pointers/linux
native=false
if [ "$(uname -sm)" = "Linux x86_64" ]; then native=true; fi

reject() {
    message=$1
    shift
    status=0
    ./ava "$@" >"$work/log" 2>&1 || status=$?
    if [ "$status" != 1 ] || ! grep -Fq "$message" "$work/log"; then
        echo "Expected '$message' from ava $*" >&2
        cat "$work/log" >&2
        exit 1
    fi
}

check_exit() {
    if "$native"; then
        chmod +x "$1"
        status=0
        "$1" || status=$?
        if [ "$status" != "$2" ]; then
            echo "$1 returned $status, expected $2" >&2
            exit 1
        fi
    fi
}

compile_c() {
    if "$native"; then
        set -- cc "$@"
    else
        set -- clang --target=x86_64-linux-gnu "$@"
    fi
    "$@" -std=c17 -Wall -Wextra -Werror -pedantic -O2 -ffreestanding \
        -fno-pic -fno-stack-protector -c
}

# The same caller can use either private counter definition.
./ava test "$c/layout.ava"
./ava test "$c/request.ava"
compile_c "$c/counter.c" -o "$work/counter.o"
compile_c -DTRACK_CALLS "$c/counter.c" -o "$work/tracked.o"
compile_c "$c/request.c" -o "$work/sample.o"
for name in counter request; do
    reject 'external call requires native execution' run "$c/$name.ava"
    ./ava emit obj "$c/$name.ava" "$work/$name-ava.o"
done
for name in counter tracked; do
    ./ava link "$work/counter-ava.o" "$work/$name.o" "$work/$name"
    check_exit "$work/$name" 42
done
./ava link "$work/request-ava.o" "$work/sample.o" "$work/request"
check_exit "$work/request" 42
sed 's/bytes = 96, alignment = 32/bytes = 32, alignment = 96/' "$c/request.ava" > "$work/declined.ava"
./ava build "$work/declined.ava" "$work/sample.o" "$work/declined"
check_exit "$work/declined" 1

# An unknown target cannot supply a value, a stride or a layout.
bad_record() {
    printf '%s\n' 'pub extern "c" type Counter' "$1" 'fn main() -> i32 { 0 }' > "$work/bad.ava"
    reject "$2" check "$work/bad.ava"
}
bad_record 'struct Box { item: &Counter }' 'opaque type requires a raw pointer'
for type in Counter '*[4]Counter' 'Option[Counter]'; do
    bad_record "struct Box { item: $type }" 'opaque type requires a raw pointer'
done
bad_record 'fn size() -> usize { size_of[Counter]() }' 'opaque type requires a raw pointer'
bad_record 'impl Counter { pub fn bytes(self) -> i32 { 0 } }' 'cannot implement an opaque type by value'
bad_record 'fn make() -> void { let value = Counter {} }' 'cannot construct an opaque type'
bad_record 'fn load(p: *Counter) -> void { let x = unsafe { *p } }' 'cannot dereference an opaque type'
bad_record 'fn load(p: *Counter) -> void { let x = unsafe { p[0] } }' 'cannot step over an opaque type'
bad_record 'fn step(p: *Counter) -> void { let q = unsafe { p.offset(1) } }' 'cannot step over an opaque type'
bad_record 'fn stride[T](p: *T) -> usize { size_of[T]() }
fn size(p: *Counter) -> usize { stride(p) }' 'opaque type cannot be a type argument'
bad_record 'extern "c" fn take(p: *Counter) -> i32' "expected 'unsafe' before 'extern'"
bad_record 'extern "c" type Arena
unsafe extern "c" fn take(p: *Counter) -> i32
fn other(p: *Arena) -> i32 { unsafe { take(p) } }' "found '*Arena'"
bad_record '@repr("c") struct Empty {}' 'nonempty concrete C record'
bad_record '@repr("c") struct Box[T] { item: T }' 'nonempty concrete C record'
bad_record '@repr("other") struct Data { x: i32 }' 'unsupported representation'
bad_record '@repr("c") enum Data { Empty }' 'expected a concrete structure'
bad_record 'struct Inner { x: u32 }
@repr("c") struct Outer { nested: Inner }' 'unsupported C record field'
for type in bool '[2]u8' 'fn(i32) -> i32' 'Option[u8]'; do
    bad_record "@repr(\"c\") struct Data { field: $type }" 'unsupported C record field'
done
sed 's/var slot: \*mut c.Void/var slot: *mut u8/' "$c/request.ava" > "$work/slot.ava"
reject "found '*mut u8'" check "$work/slot.ava"
sed 's/request: \*Request/request: Request/' "$c/request.ava" > "$work/value.ava"
# Lesson 55 accepts Request by value. The old pointer argument still fails.
reject "found 'Request'" check "$work/value.ava"
sed '/@repr/d' "$c/request.ava" > "$work/plain.ava"
reject 'unsupported C parameter type' check "$work/plain.ava"

# Compile clients against generated interfaces in isolation.
publish() {
    ./ava emit obj "$1" "$2.o" --as-library --module "$3"
    grep -q '^// ava-interface format=10 ' "$2.ava"
}
# Ask for the earliest format that can describe the entire signature.
printf '%s\n' 'pub struct Empty {}' 'pub fn empty() -> Empty { Empty {} }' > "$work/empty.ava"
printf '%s\n' 'pub fn size(v: &[?]u8) -> isize { 42 }' > "$work/view.ava"
printf '%s\n' 'pub fn size(p: *u8, v: &[?]u8) -> isize { 42 }' > "$work/mixed.ava"
for pair in empty:4 view:9 mixed:10; do
    name=${pair%:*}
    ./ava show interface "$work/$name.ava" --as-library --module acme.formats > "$work/interface"
    grep -q "^// ava-interface format=${pair#*:} " "$work/interface"
done

client=$work/client
mkdir "$client"
publish "$api/provider.ava" "$work/meter" acme.meter
cp "$work/meter.ava" "$api/client.ava" "$client/"
grep -Fq 'pub extern "c" type Counter' "$client/meter.ava"
grep -Fq '@repr("c")' "$client/meter.ava"
./ava check "$client/client.ava"
reject 'external call requires native execution' run "$client/client.ava"
./ava emit obj "$client/client.ava" "$work/client.o"
reject 'acme.meter.acquire' link "$work/client.o" "$work/counter.o" "$work/missing"
reject "symbol 'counter'" link "$work/client.o" "$work/meter.o" "$work/missing"
for name in counter tracked; do
    ./ava link "$work/client.o" "$work/meter.o" "$work/$name.o" "$work/app-$name"
    check_exit "$work/app-$name" 42
done
cp "$api/api.ava" "$api/users.ava" "$client/"
publish "$client/api.ava" "$client/front" acme.front
grep -Fq 'type Counter as Handle' "$client/front.ava"
./ava build "$client/users.ava" "$work/meter.o" "$work/counter.o" "$work/aliases"
check_exit "$work/aliases" 42
printf '%s\n' 'import "./front.ava" { Handle }' \
    'fn main() -> i32 { size_of[Handle]() as i32 }' > "$client/opaque.ava"
reject 'opaque type requires a raw pointer' check "$client/opaque.ava"
publish "$api/provider.ava" "$client/second" other.meter
sed 's|./meter.ava|./second.ava|' "$api/users.ava" > "$client/other.ava"
reject "found '*mut Handle'" check "$client/other.ava"
sed 's/extern "c" type Counter as Handle/struct Counter as Handle {}/' "$client/front.ava" > "$client/fake.ava"
sed 's|./front.ava|./fake.ava|' "$api/users.ava" > "$client/conflict.ava"
reject 'conflicting type declaration' check "$client/conflict.ava"
sed '/@repr/d' "$client/front.ava" > "$client/fake.ava"
reject 'conflicting type declaration' check "$client/conflict.ava"

# Change one contract at a time. Keep the old client.o for each link attempt.
for change in writable reordered ordinary; do
    dir=$work/$change
    mkdir "$dir"
    case $change in
        writable) sed 's/request: \*Request/request: *mut Request/' "$api/provider.ava" ;;
        reordered) sed 's/pub bytes:/pub tmp:/;s/pub alignment:/pub bytes:/;s/pub tmp:/pub alignment:/' "$api/provider.ava" ;;
        ordinary) sed '/@repr/d' "$api/provider.ava" ;;
    esac > "$dir/source.ava"
    publish "$dir/source.ava" "$dir/meter" acme.meter
    reject 'acme.meter.charge' link "$work/client.o" "$dir/meter.o" "$work/counter.o" "$dir/old"
    case $change in
        writable) grep -Fq '*mut #1 acme.meter.Request' "$work/log" ;;
        reordered) grep -Fq 'first differing field: Request.bytes vs Request.alignment' "$work/log" ;;
        ordinary) grep -Fq '@repr("c")' "$work/log" ;;
    esac
    cp "$api/client.ava" "$dir/"
    if [ "$change" = writable ]; then
        reject "expected '*mut Request'" check "$dir/client.ava"
        sed 's/let request/var request/;s/address: \*Request = ptr.from/address: *mut Request = ptr.from_mut/' \
            "$api/client.ava" > "$dir/client.ava"
    fi
    ./ava build "$dir/client.ava" "$dir/meter.o" "$work/counter.o" "$dir/new"
    check_exit "$dir/new" 42
done
publish "$api/links.ava" "$client/links" acme.links
./ava show link-names "$api/links.ava" --as-library --module acme.links > "$work/names"
grep -Fq '.next.mutptr.b0' "$work/names"
grep -Fq '.pub.item.mutptr.b2' "$work/names"
cp "$api/link-client.ava" "$client/"
./ava emit obj "$client/link-client.ava" "$work/node.o"
./ava link "$work/node.o" "$client/links.o" "$work/nodes"
check_exit "$work/nodes" 42
sed 's/slot: \*mut \*mut Counter/slot: *mut *Counter/' "$api/links.ava" > "$work/altered.ava"
publish "$work/altered.ava" "$work/links" acme.links
cp "$api/link-client.ava" "$work/"
reject "expected '*mut *Counter'" check "$work/link-client.ava"
reject 'acme.links.inspect' link "$work/node.o" "$work/links.o" "$work/old"

publish "$api/defaults.ava" "$client/defaults" acme.defaults
grep -Fq '*mut Counter = null' "$client/defaults.ava"
cp "$api/default-client.ava" "$client/"
./ava build "$client/default-client.ava" "$client/defaults.o" "$work/defaults"
check_exit "$work/defaults" 42
publish "$api/memory.ava" "$client/memory" acme.memory
grep -Fq 'module "ava.std.c"' "$client/memory.ava"
cp "$api/storage.ava" "$client/"
awk 'NR==1 { first=$0; next } { print } NR==2 { print first }' "$api/storage.ava" > "$client/reverse.ava"
for order in storage reverse; do
    ./ava build "$client/$order.ava" "$client/memory.o" "$work/$order"
    check_exit "$work/$order" 42
done
echo 'C records and interface checks passed.'

# The request number is still a usize. Only the additional words accept pointers.
./ava check "$io/request.ava"
request() {
    {
        sed -e 's/{ raw }/{ raw, io }/' -e '/unsafe { raw.syscall/,$d' "$io/request.ava"
        printf '    %s\n}\nfn main() -> i32 { 0 }\n' "$1"
    } > "$work/request.ava"
    if [ "$#" = 1 ]; then
        ./ava check "$work/request.ava"
    else
        reject "$2" check "$work/request.ava"
    fi
}
request 'unsafe { raw.syscall(0, 0, bytes[0], bytes.len()) }'
request 'unsafe { raw.syscall(0, 0, &mut bytes[0], bytes.len()) }' 'expected an integer or raw data pointer as a system call argument'
request 'unsafe { raw.syscall(0, 0, &mut bytes[..], bytes.len()) }' 'expected an integer or raw data pointer as a system call argument'
request 'unsafe { raw.syscall(p, 0, p, bytes.len()) }' "expected 'usize'"
request 'unsafe { raw.syscall(0, 0, false, bytes.len()) }' 'integer or raw data pointer'
request 'unsafe { raw.syscall(0, 0, main, bytes.len()) }' 'integer or raw data pointer'
request 'unsafe { raw.syscall(0, 0, p, 1, 2, 3, 4, 5) }' 'at most six words'
request 'unsafe { io.read(0, p, 1) }'
request 'unsafe { io.write(1, p, 1) }'
request 'unsafe { io.read(0, p as *u8, 1) }' "expected '*mut u8'"
request 'io.read(0, p, 1)' 'unsafe'

./ava show ir "$io/echo.ava" > "$work/echo.ir"
test "$(grep -Fc 'linux_syscall.i64' "$work/echo.ir")" = 2
test "$(grep -Fc 'ptr.cast.usize' "$work/echo.ir")" = 2
./ava show asm "$io/fourth.ava" > "$work/fourth.s"
grep -Fq 'mov rcx, QWORD PTR [rbp - 16]' "$work/fourth.s"
grep -Fq 'mov r10, QWORD PTR [rbp - 104]' "$work/fourth.s"
reject 'pointer representation requires native execution' run "$io/echo.ava"
for binding in const let; do
    sed "s/const answer/$binding answer/" "$io/choose.ava" > "$work/skipped.ava"
    test "$(./ava eval "$work/skipped.ava")" = 42
    sed 's/choose(false)/choose(true)/' "$work/skipped.ava" > "$work/taken.ava"
    if [ "$binding" = const ]; then
        reject 'compile-time error: pointer representation requires native execution' check "$work/taken.ava"
    else
        ./ava check "$work/taken.ava"
        reject 'runtime error: pointer representation requires native execution' run "$work/taken.ava"
    fi
done

for name in array-result bad-fd boundary early guard tuple-result; do
    ./ava build "examples/syscalls/$name.ava" "$work/$name"
    check_exit "$work/$name" 42
done
sed 's/io.write(1, p, used)/io.write(1, p, capacity)/' "$io/echo.ava" > "$work/capacity.ava"
sed 's/io.read(0, p/io.read(-1, p/' "$io/echo.ava" > "$work/bad-read.ava"
sed 's/io.write(1, p/io.write(-1, p/' "$io/echo.ava" > "$work/bad-write.ava"
sed 's/storage\[1\.\.5\]/storage[2..5]/' "$io/echo.ava" > "$work/offset.ava"
./ava build "$io/echo.ava" "$work/echo-ava"
for name in capacity bad-read bad-write offset; do
    ./ava build "$work/$name.ava" "$work/$name-ava"
done
if "$native"; then
    cd "$work"
    chmod +x echo-ava capacity-ava bad-read-ava bad-write-ava offset-ava
    probe() {
        printf '%s' "$1" > input
        printf '%s' "$2" > expected
        ./echo-ava < input > actual 2> errors
        test ! -s errors
        cmp expected actual
    }
    probe '' ''
    probe '7' '7'
    probe '4+2' '4+2'
    probe 'WXYZ' 'WXYZ'
    probe 'ABCDE' 'ABCD'
    printf '4\000%s' '2' > input
    test "$(wc -c < input)" -eq 3
    ./echo-ava < input > actual 2> errors
    test ! -s errors
    cmp input actual
    printf '42' > input
    ./offset-ava < input > actual 2> errors
    test ! -s errors
    cmp input actual
    printf '4+2' > input
    for name in capacity bad-read bad-write; do
        status=0
        "./$name-ava" < input > actual 2> errors || status=$?
        test ! -s errors
        case $name in
            capacity)
                test "$status" = 6
                printf '4+29' > expected
                cmp expected actual ;;
            bad-read)
                test "$status" = 2
                test ! -s actual ;;
            bad-write)
                test "$status" = 5
                test ! -s actual ;;
        esac
    done
    ./bad-write-ava < /dev/null > actual 2> errors
    test ! -s actual
    test ! -s errors
    echo 'Linux executable and byte transfer checks passed.'
fi
echo 'System call checks passed.'
