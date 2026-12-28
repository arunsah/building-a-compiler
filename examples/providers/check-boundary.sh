#!/bin/sh
# Run from the companion root. Generate interfaces in a fresh directory.
set -eu
ava=${AVA:-./ava}
ava=$(cd "$(dirname "$ava")" && pwd)/$(basename "$ava")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cp examples/providers/boundary/*.ava "$work/"
sed '/^fn main()/,$d' examples/providers/scanner.ava > "$work/scanner.inc"
cd "$work"
native=false
if [ "$(uname -sm)" = 'Linux x86_64' ]; then native=true; fi

reject() {
    reason=$1
    shift
    status=0
    "$ava" "$@" >rejection 2>&1 || status=$?
    if [ "$status" -ne 1 ] || ! grep -Fq "$reason" rejection; then
        echo "Expected '$reason' from $*" >&2
        cat rejection >&2
        exit 1
    fi
}

library() {
    "$ava" emit obj "$1.ava" "$2.o" --as-library --module "acme.$3"
}

run() {
    if "$native"; then
        chmod +x "$1"
        status=0
        printf '%s' "${3:-}" | "./$1" >actual 2>diagnostic || status=$?
        printf '%s' "${4:-}" >expected
        if [ "$status" -ne "$2" ] || ! cmp expected actual || [ -s diagnostic ]; then
            echo "$1 returned $status, expected $2 for input '${3:-}'" >&2
            cat diagnostic >&2
            exit 1
        fi
    fi
}

# Both raw pointers survive. The two indistinguishable cursor snapshots
# are ordinary values, without any allocator contract.
sed 's/ptr.from(output)/ptr.from(scratch)/' origin.ava >other.ava
library origin raw storage
library other replacement storage
cmp raw.ava replacement.ava
grep -q 'format=10 ' raw.ava
cat >raw-client.ava <<'AVA'
import "./raw.ava" { select as choose }
fn main() -> i32 {
    let a: i32 = 42
    let b: i32 = 99
    let f = choose
    let p = f() with (output = a, scratch = b)
    // Both possible referents survive this read.
    unsafe { *p }
}
AVA
"$ava" emit obj raw-client.ava raw-client.o
"$ava" link raw-client.o raw.o original
"$ava" link raw-client.o replacement.o other
run original 42
run other 99

sed '/^    reset(arena)/,/^    arena.cell = 19/d' restored.ava >preserved.ava
library preserved stable cursor
library restored changed cursor
cmp stable.ava changed.ava
cat >cursor.ava <<'AVA'
import "./stable.ava" { Arena, attempt }
fn main() -> i32 {
    var arena = Arena { used = 1, cell = 19 }
    if attempt(arena) != Result.Err(7u8) { return -1 }
    if arena.used != 1 or arena.cell != 19 { return -2 }
    42
}
AVA
"$ava" emit obj cursor.ava cursor.o
for version in stable changed; do
    "$ava" link cursor.o "$version.o" "$version"
    run "$version" 42
done

library delivery storage storage
grep -q 'format=11 ' storage.ava
grep -Fq 'v1.i0.g2.vOk.p0.r2.t0.end' storage.ava
grep -Fq 'v1.i0.g6.vOk.p0.vOk.p0.r2.t0.end.vErr.p0.r4.t0.end.end' storage.ava
grep -Fq 'v1.i0.g1.r1.t1' storage.ava
for name in client variants loan array; do
    "$ava" emit obj "$name.ava" "$name.o"
    "$ava" link "$name.o" storage.o "$name"
    run "$name" 42
done

# A method may use the same summary. A public type called memory0 forces
# the interface writer to select another name for the shared memory module.
library methods api methods
grep -q 'import "std/memory" as memory1' api.ava
"$ava" emit obj method-client.ava method-client.o
"$ava" link method-client.o api.o method
run method 42

# Imported owners survive aliases, known function values and re-exports.
cat >relay.ava <<'AVA'
pub import "./storage.ava" { deliver as send }
pub fn marker() -> i32 { 0 }
AVA
library relay facade relay
sed 's@storage.ava" { deliver as receive, observe }@facade.ava" { send as receive }\
import "./storage.ava" { observe }@' client.ava >via.ava
"$ava" emit obj via.ava via.o
"$ava" link via.o storage.o via
run via 42

invalid='access would invalidate a live allocation or its backing storage'
sed 's/second.reset()/first.reset()/' variants.ava >wrong.ava
reject "$invalid" check wrong.ava
sed 's/output = child/output = parent/' loan.ava >wrong.ava
reject "$invalid" check wrong.ava
sed '/let pair =/i\
    bytes[0] = 1
' array.ava >wrong.ava
reject "$invalid" check wrong.ava
sed '/second.reset()/d; /drop(item)/i\
    first.reset()
' client.ava >wrong.ava
reject "$invalid" check wrong.ava

# A function parameter has no known implementation. A matching signature
# alone cannot promise that an imported callback preserves a live grant.
cat >unknown.ava <<'AVA'
import "std/memory" { Arena }
import "./storage.ava" { deliver, observe }
fn invoke(f: fn(&mut Arena) -> usize, a: &mut Arena) -> usize { f(a) }
fn main() -> i32 {
    var a: [32]u8 = 0
    var b: [32]u8 = 0
    var first = Arena.new(a)
    var second = Arena.new(b)
    let item = deliver(42) with (output = first, scratch = second) catch _ { return 1 }
    let _ = invoke(observe, first)
    item.value()
}
AVA
reject "$invalid" check unknown.ava

# The same object can use a different calculation under the same contract.
sed 's/pack(n) with/pack(n + 1) with/' delivery.ava >plus.ava
library plus compatible storage
cmp storage.ava compatible.ava
"$ava" link client.o compatible.o plus
run plus 43

# A different result origin, or losing preservation through a deferred
# operation, must be visible both to the linker and to a fresh checker.
sed 's/pack(n) with (allocator = output)/pack(n) with (allocator = scratch)/' delivery.ava >switched.ava
sed 's/{ a.used() }/{ defer a.reset()\
    a.used() }/' delivery.ava >reset.ava
for change in switched reset; do
    library "$change" new-"$change" storage
    reject 'ownership contract differs' link client.o new-"$change".o bad
    sed "s/storage.ava/new-$change.ava/" client.ava >wrong.ava
    reject "$invalid" check wrong.ava
done
sed 's/allocator = scratch/allocator = output/' delivery.ava >rerouted.ava
library rerouted retry storage
reject 'ownership contract differs' link variants.o retry.o bad
sed 's/storage.ava/retry.ava/' variants.ava >wrong.ava
reject "$invalid" check wrong.ava

# Both versions grow both providers. Only the returned origin changes.
cat >choose.ava <<'AVA'
import "std/memory" { Arena, AllocError, Box }
pub fn choose(a: &mut Arena, b: &mut Arena) -> Result[Box[i32], AllocError] {
    let x = Box[i32].new(42) with (allocator = a)?
    let y = Box[i32].new(99) with (allocator = b)?
    Result.Ok(x)
}
AVA
sed 's/Result.Ok(x)/Result.Ok(y)/' choose.ava >other-choice.ava
library choose first-choice choose
library other-choice second-choice choose
grep -q 'v1.i0.g3.vOk.p0.r1.t0' first-choice.ava
grep -q 'v1.i0.g3.vOk.p0.r2.t0' second-choice.ava
cat >choose-client.ava <<'AVA'
import "std/memory" { Arena }
import "./first-choice.ava" { choose }
fn main() -> i32 {
    var a: [32]u8 = 0
    var b: [32]u8 = 0
    var first = Arena.new(a)
    var second = Arena.new(b)
    let item = choose(first, second) catch _ { return 1 }
    item.value()
}
AVA
"$ava" emit obj choose-client.ava choose-client.o
"$ava" link choose-client.o first-choice.o choice
run choice 42
reject 'ownership contract differs' link choose-client.o second-choice.o bad

# Reject bad metadata before the caller can rely on it.
sed 's/storage.ava/malformed.ava/' client.ava >bad-client.ava
for mutation in 's/r2.t0/r8.t0/' 's/r2.t0/r2.t4/' 's/vOk.p0/vOk.p1/' 's/i0.g2/i1.g2/' 's/r2.t0/r2/' ; do
    sed "$mutation" storage.ava >malformed.ava
    reject 'invalid allocator ownership contract' check bad-client.ava
done
sed '/@ownership/d' storage.ava >malformed.ava
reject 'missing ownership contract' check bad-client.ava
sed 's/format=11/format=10/' storage.ava >malformed.ava
reject 'requires interface format 11' check bad-client.ava
sed 's/format=11/format=999/' storage.ava >malformed.ava
reject 'incompatible or malformed Ava interface header' check bad-client.ava

# A resource-free move-only record still has a distinct copy contract.
cat >token.ava <<'AVA'
@move_only
pub struct Token { code: i32 }
pub fn issue() -> Token { Token { code = 42 } }
pub fn read(t: &Token) -> i32 { t.code }
AVA
sed '/@move_only/d' token.ava >copied.ava
library token tokens tokens
library copied copyable tokens
grep -q 'format=8 ' tokens.ava
cat >token-client.ava <<'AVA'
import "./tokens.ava" { issue, read }
fn main() -> i32 {
    let item = issue()
    read(item)
}
AVA
"$ava" emit obj token-client.ava token-client.o
"$ava" link token-client.o tokens.o token
run token 42
reject 'Token.move.' link token-client.o copyable.o bad

# A provider-only hook sees its field alive. Its client moves the ticket
# and drops it once. The field subsequently retires in the original arena.
library ticket tickets tickets
grep -q '@destroy' tickets.ava
"$ava" emit obj retire.ava retire.o
"$ava" link retire.o tickets.o retire
run retire 42 '' T
sed 's/\[84\]/[85]/' ticket.ava >updated.ava
library updated new-ticket tickets
cmp tickets.ava new-ticket.ava
"$ava" link retire.o new-ticket.o updated
run updated 42 '' U
sed -e '/^impl Drop/,/^}/d' -e '/^pub struct Ticket/i\
@move_only
' ticket.ava >plain.ava
library plain no-hook tickets
sed 's/tickets.ava/no-hook.ava/' retire.ava >old.ava
"$ava" emit obj old.ava old.o
reject 'undefined symbol' link old.o tickets.o bad
reject 'undefined symbol' link retire.o no-hook.o bad

# These three providers return only a number or a problem. The same client
# can link against each, including when it needs one more byte of input.
for version in local direct mapped; do
    cp scanner.inc "$version.ava"
    echo 'pub fn calculate(source: &[?]u8) -> Result[i32, Problem] {' >>"$version.ava"
    case "$version" in
        local) echo '    var bytes: [96]u8 = 0
    var arena = Arena.new(bytes)
    once(source, arena)' ;;
        direct) echo '    var pages = PageAllocator.new()
    once(source, pages)' ;;
        mapped) echo '    var pages = PageAllocator.new()
    shared(source, pages)' ;;
    esac >>"$version.ava"
    echo '}' >>"$version.ava"
    library "$version" "provider-$version" calc
    if [ "$version" = local ]; then
        cp provider-local.ava calc.ava
        grep -q 'format=9 ' calc.ava
        "$ava" emit obj next-read.ava next-read.o
    fi
    cmp calc.ava "provider-$version.ava"
    "$ava" link next-read.o "provider-$version.o" "$version"
    run "$version" 42 '19 + 23'
    run "$version" 6 '19 + 2x'
    run "$version" 80 '19 + 234'
    run "$version" 42 '19 + 23 '
    run "$version" 93 '19 + 23  '
    run "$version" 80 '19 + 2'
done
echo "Separate compilation and scanner checks passed. Native execution on this host = $native."
