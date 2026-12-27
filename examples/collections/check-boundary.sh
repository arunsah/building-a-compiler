#!/bin/sh
# Compile concrete providers and clients independently, then reuse client.o.
set -eu
ava=${AVA:-./ava}
ava=$(cd "$(dirname "$ava")" && pwd)/$(basename "$ava")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cp examples/collections/boundary/* "$work/"
cp examples/sharing/two-providers.ava "$work/base.ava"
sed '/^fn main()/,$d' examples/collections/report.ava > "$work/digits.ava"
cd "$work"
reject() {
    message=$1
    shift
    status=0
    "$ava" "$@" >log 2>&1 || status=$?
    if [ "$status" -ne 1 ] || ! grep -Fq "$message" log; then
        echo "Expected $message from $*"; cat log; exit 1
    fi
}
provide() {
    "$ava" emit obj "$1.ava" "$2.o" --as-library --module "acme.$3"
}
run() {
    if [ "$(uname -sm)" = 'Linux x86_64' ]; then
        chmod +x "$1"
        status=0
        "./$1" || status=$?
        test "$status" = 42 || { echo "$1 exited $status"; exit 1; }
    fi
}
provide forward pairs pairs
grep -Fq 'v2.i0.g0.l0.p0.r1.t0.end.p1.r2.t0.end' pairs.ava
grep -Fq 'v2.i0.g0.l0.p0.r2.t0.end.p1.r1.t0.end' pairs.ava
grep -Fq 'v1.i0.g0.p0.r1.t0.end.p1.r2.t0.end' pairs.ava
for name in relay reverse; do
    { echo "import \"./pairs.ava\" { $name }"; sed "s/Result.Ok((a, b))/Result.Ok($name((a, b)))/" base.ava; } > "$name.ava"
done
reject 'access would invalidate' check reverse.ava
"$ava" emit obj relay.ava client.o
"$ava" link client.o pairs.o original
run original
sed 's/^    items$/    let (x, y) = items; (y, x)/' forward.ava > changed.ava
provide changed swapped pairs
reject 'ownership contract differs' link client.o swapped.o bad
sed 's/^    items$/    let (x, y) = items; (x, y)/' forward.ava > compatible.ava
provide compatible same pairs
cmp pairs.ava same.ava
"$ava" link client.o same.o relinked
run relinked
sed 's/\.r2\.t0/.r4.t0/g' pairs.ava > corrupt.ava
sed 's/pairs.ava/corrupt.ava/' relay.ava > wrong.ava
reject 'invalid allocator ownership contract' check wrong.ava

provide manage ops manage
grep -Fq 'v2.i0.g0.l0.w0.store.r2.t0.r0.t0.end.end' ops.ava
grep -Fq 'v2.i0.g0.l8' ops.ava
grep -Fq '.u0.store.r8.t0.r18.t0.end.end.u1.store.r8.t0.r16.t0.end.end' ops.ava
"$ava" emit obj declined.ava declined.o
"$ava" link declined.o ops.o no_install
run no_install
# Swap the outcome guarantees while keeping their union and signature unchanged.
sed -e 's/return Result.Err(1u8)/return Result.Ok(())/' \
    -e 's/^    Result.Ok(())$/    Result.Err(1u8)/' manage.ava > opposite.ava
provide opposite flipped manage
grep -Fq '.w0.store.r8.t0.r18.t0.end.u0.store.r8.t0.r16.t0.end.end.u1.store.r8.t0.r18.t0.end.end' flipped.ava
reject 'ownership contract differs' link declined.o flipped.o invalid
sed 's/ops.ava/flipped.ava/' declined.ava > stale.ava
reject 'access would invalidate' check stale.ava
"$ava" emit obj reset.ava reset.o
"$ava" link reset.o ops.o use_buffer
run use_buffer
sed 's/^    buffer.clear()$/    let _ = buffer.len()/' manage.ava > keep.ava
provide keep unchanged manage
reject 'ownership contract differs' link reset.o unchanged.o mismatch
sed 's/ops.ava/unchanged.ava/' reset.ava > unsafe-reset.ava
reject 'access would invalidate' check unsafe-reset.ava

# The package entry point re-exports separate files. Private helpers stay internal.
provide names club club
for pair in "ArrayList as History" "HashMap as Scores" "HashSet as Members"; do
    grep -Fq "pub import \"std/collections\" { $pair }" club.ava
done
grep -Fq 'package0.HashSet[i32]' club.ava
if grep -Fq 'internal/' club.ava; then exit 1; fi
"$ava" emit obj members.ava members.o
"$ava" link members.o club.o roster
run roster
echo 'import "std/collections" { drain_next }' > hidden.ava
echo 'fn main() -> i32 { 42 }' >> hidden.ava
reject "unknown imported name 'drain_next'" check hidden.ava

cat index.inc >> digits.ava
provide digits indices index
grep -Fq 'import "std/collections" as package0' indices.ava
grep -Fq 'package0.HashMap[i32, package0.ArrayList[usize]]' indices.ava
grep -Fq 'v2.i0.g12.l0' indices.ava
grep -Fq '.store.r4.t0.r8.t0.end' indices.ava
"$ava" emit obj reader.ava reader.o
"$ava" link reader.o indices.o inspect
run inspect
sed '/positions.clear()/d' reader.ava > live.ava
reject 'access would invalidate' check live.ava
sed 's/offsets.reset()/tables.reset()/' reader.ava > retained.ava
reject 'access would invalidate' check retained.ava
echo "Verified relay, reversed paths, mutable effects and separate scanner index."

# A published alias and a returned bounded owner.
provide jobs ready jobs
grep -Fq 'package0.ArrayStack[i32]' ready.ava
grep -Fq 'package0.FixedStack[i32, 2usize]' ready.ava
"$ava" emit obj dispatch.ava dispatch.o
"$ava" link dispatch.o ready.o jobs-first
run jobs-first
sed 's/Stack\[i32\]/ArrayStack[i32]/g; s/{ Stack,/{ ArrayStack,/' jobs.ava > spelled.ava
provide spelled explicit jobs
cmp ready.ava explicit.ava
"$ava" link dispatch.o explicit.o jobs-second
run jobs-second
sed 's/Stack\[i32, 2\]/Stack[i32, 3]/g' jobs.ava > bigger.ava
provide bigger three jobs
reject 'first differing field' link dispatch.o three.o stale-jobs
sed 's/    drop(job)/    owner.reset()\n    drop(job)/' dispatch.ava > too-soon.ava
reject 'access would invalidate' check too-soon.ava
echo "Verified the stack alias, bound and retained rejected owner."
