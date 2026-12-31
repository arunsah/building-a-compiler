#!/bin/sh
# Run at the companion root. Build every main and execute ELF only on Linux.
set -eu
ava=${AVA:-./ava}
dir=examples/ordering
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
native=false
if [ "$(uname -s)-$(uname -m)" = Linux-x86_64 ]; then native=true; fi
check_main() {
    path=$1
    expected=$2
    name=$(basename "$path" .ava)
    result=$("$ava" eval "$path")
    if [ "$result" != "$expected" ]; then echo "$name returned $result, expected $expected" >&2; exit 1; fi
    "$ava" build "$path" "$tmp/$name"
    if "$native"; then
        chmod +x "$tmp/$name"
        code=0
        "$tmp/$name" || code=$?
        if [ "$code" -ne "$(((expected % 256 + 256) % 256))" ]; then echo "$name native result $code" >&2; exit 1; fi
    fi
    echo "$name returned $result"
}
for path in "$dir"/*.ava; do
    case "$path" in
        */jobs.ava) expected=273 ;;
        */float-key.ava) expected=216 ;;
        */length.ava) expected=1 ;;
        *) expected=42 ;;
    esac
    if grep -q '^test ' "$path"; then "$ava" test "$path" --steps 20000000; fi
    check_main "$path" "$expected"
done
"$ava" test lib/std/collections/internal/tree_map.ava --steps 20000000
"$ava" emit obj "$dir/interface/provider.ava" "$tmp/jobs.o" --as-library --module acme.jobs
grep -F '@derive(Equal, package0.Order)' "$tmp/jobs.ava"
cp "$dir/interface/client.ava" "$tmp/client.ava"
check_main "$tmp/client.ava" 42
reject() {
    cp "$dir/rejected/$1.inc" "$tmp/bad.ava"
    code=0
    "$ava" check "$tmp/bad.ava" >"$tmp/log" 2>&1 || code=$?
    if [ "$code" -ne 1 ] || ! grep -Fq "$2" "$tmp/log"; then
        echo "Unexpected result for $1" >&2
        cat "$tmp/log" >&2
        exit 1
    fi
    echo "Rejected $1"
}
for f in alias implicit-alias overlap; do reject "$f" "cannot take exclusive access"; done
for f in relay-conflict returned; do reject "$f" "owner access conflicts with a live borrow"; done
reject field "as the field value"
reject local "as the initialiser"
reject result "as the function result"
reject leak "cannot return a loan"
reject ticket "a parameter default requires Copy"
reject twice "used after being moved"
reject nan "cannot derive Order"
reject not-order "@derive requires"
reject conflict "operator conflicts with Order.compare"
reject axis "view axis out of bounds"
reject shared "cannot borrow an immutable binding exclusively"
reject float "does not satisfy 'Order'"
reject duplicate "duplicate implementation"
reject invariant "expected private runtime.invariant (bool) -> void"
reject saved-line "a loop loan cannot escape its advance"
reject forwarded "owner access conflicts with a live borrow"

expect_failure() {
    reason=$1
    shift
    status=0
    "$@" >"$tmp/failure" 2>&1 || status=$?
    if [ "$status" != 1 ] || ! grep -Fq "$reason" "$tmp/failure"; then
        echo "Expected $reason from $*" >&2
        cat "$tmp/failure" >&2
        exit 1
    fi
}
# Aliases and wrappers retain the same iteration and provider loans.
sed 's/saved = Option.Some(\&mut line)/let loan = Option.Some(\&mut line)\
            saved = loan\
            continue/' "$dir/rejected/saved-line.inc" >"$tmp/continued.ava"
expect_failure 'a loop loan cannot escape its advance' "$ava" check "$tmp/continued.ava"
sed 's/let loan = current()/let loan = current() with (log = log)/' "$dir/rejected/forwarded.inc" >"$tmp/explicit.ava"
sed 's/log = 10/let second = current()\
    add(second)/' "$dir/rejected/forwarded.inc" >"$tmp/two.ava"
sed -e 's/Option\[&mut i32\]/Option[\&i32]/g' -e 's/v += 1/let _ = v + 1/' \
    "$dir/rejected/forwarded.inc" >"$tmp/shared.ava"
for case_name in explicit two shared; do
    expect_failure 'live borrow' "$ava" check "$tmp/$case_name.ava"
done
echo 'Checked retained loans'

# Generate both descriptions with the same published module identity.
phase() {
    "$ava" emit obj "$1" "$tmp/$2.o" --as-library --module acme.ops
}
src="$dir/interface/phases.ava"
client="$dir/interface/phase-client.ava"
sed 's/Parse = 90, Emit = 10/Emit = 10, Parse = 90/' "$src" >"$tmp/reordered.ava"
phase "$src" first
phase "$src" same
phase "$tmp/reordered.ava" second
sed 's/second.ava/same.ava/' "$client" >"$tmp/aliases.ava"
check_main "$tmp/aliases.ava" 42
cp "$client" "$tmp/left.ava"
sed '1h;1d;2G' "$client" >"$tmp/right.ava"
for side in left right; do
    expect_failure 'conflicting enum variant' "$ava" check "$tmp/$side.ava"
    grep -Fq 'previous declaration' "$tmp/failure"
done
sed 's/@derive(Order)/@derive(Equal)/' "$src" >"$tmp/plain.ava"
sed 's/@derive(Order)/@derive(Equal)/' "$tmp/reordered.ava" >"$tmp/plain-reordered.ava"
phase "$tmp/plain.ava" plain1
phase "$tmp/plain-reordered.ava" plain2
sed -e 's/first.ava/plain1.ava/' -e 's/second.ava/plain2.ava/' \
    -e 's/A.Parse < B.Emit/A.Parse == B.Parse/' "$client" >"$tmp/compatible.ava"
check_main "$tmp/compatible.ava" 42
echo 'Checked both declaration orders'

fault() {
    name=$1
    message=$2
    native_message=$3
    shift 3
    expect_failure "$message" "$ava" run "$tmp/$name.ava" "$@"
    "$ava" build "$tmp/$name.ava" "$tmp/$name" "$@"
    if "$native"; then
        chmod +x "$tmp/$name"
        expect_failure "$native_message" "$tmp/$name"
    fi
    echo "Checked $name failure"
}
for axis in -4 3 -9223372036854775808; do
    sed "s/mark(cube, -2)/mark(cube, ${axis}isize)/" "$dir/lines.ava" >"$tmp/axis$axis.ava"
    fault "axis$axis" "axis $axis out of bounds for rank 3" 'axis out of bounds'
done
cp "$dir/rejected/lost-entry.inc" "$tmp/lost.ava"
fault lost 'invariant failed' 'invariant failed'
sed -e '/if self.reads == 1/d' -e '/self.reads += 1/a\
        if self.reads == 2 { return Option.None }
' "$tmp/lost.ava" >"$tmp/lost-pop.ava"
fault lost-pop 'invariant failed' 'invariant failed' --contracts=off
sed '/if self.reads == 1/d' "$tmp/lost.ava" >"$tmp/reliable.ava"
check_main "$tmp/reliable.ava" 136
sed 's/return Ordering.Equal/return self.value.to_bits().compare(other.value.to_bits())/' \
    "$dir/float-key.ava" >"$tmp/payload-order.ava"
check_main "$tmp/payload-order.ava" -4
echo "Ordering passed. Native execution on this host = $native."
