# Which permissions did the client compile against?

Use the same shell throughout and run from the repository root. Keep generated interfaces beside the clients, separate from the provider sources.

```sh
d=examples/references/libraries
out=$(mktemp -d)
cp "$d"/client/*.ava "$out/"
for name in shared exclusive value copy; do
    ./ava emit obj "$d/provider/$name.ava" "$out/$name.o" --as-library --module acme.buffers
done
cat "$out/shared.ava"
cmp "$out/value.ava" "$out/copy.ava"
./ava emit obj "$out/client.ava" "$out/client.o"
./ava link "$out/client.o" "$out/shared.o" "$out/read"
```

The [client](client/client.ava) supplies immutable data. Its [provider](provider/shared.ava) requests shared access. The two value interfaces match because [var](provider/copy.ava) changes only the callee's private copy. The value interfaces use format 7 and the reference interfaces use format 8.

## What if the provider needs to write?

The following link is expected to fail. The old client asks for `&[17]u8` and the [replacement](provider/exclusive.ava) requests `&mut [17]u8`.

```sh
./ava link "$out/client.o" "$out/exclusive.o" "$out/rejected"
```

Try the opposite change. The [second client](client/reborrow.ava) starts with exclusive access. Linking it against the shared provider without recompiling still fails.

```sh
./ava emit obj "$out/reborrow.ava" "$out/reborrow.o"
./ava link "$out/reborrow.o" "$out/exclusive.o" "$out/original"
./ava link "$out/reborrow.o" "$out/shared.o" "$out/stale"
```

Import the shared interface and compile the same call again. The compiler can now create a shared reborrow.

```sh
sed 's/exclusive.ava/shared.ava/' "$out/reborrow.ava" > "$out/fresh.ava"
./ava emit obj "$out/fresh.ava" "$out/fresh.o"
./ava link "$out/fresh.o" "$out/shared.o" "$out/recompiled"
```

## What about a callback?

Only the permission on the nested callback changes between [visit](provider/visit.ava) and [changed](provider/changed.ava). The last link fails. Inspect both function signatures in the diagnostic.

```sh
for name in visit changed; do
    ./ava emit obj "$d/provider/$name.ava" "$out/$name.o" --as-library --module acme.tasks
done
./ava emit obj "$out/visit-client.ava" "$out/callback.o"
./ava link "$out/callback.o" "$out/visit.o" "$out/visit"
./ava link "$out/callback.o" "$out/changed.o" "$out/wrong-callback"
```

## Can a scanner update its caller's buffer?

The [scanner](provider/scanner.ava) exports a fixed five-byte entry point. Its generic implementation stays in the provider. Find the shared input, mutable contextual parameter and shared receiver in the generated interface.

```sh
./ava emit obj "$d/provider/scanner.ava" "$out/api.o" --as-library --module acme.scan
cat "$out/api.ava"
./ava emit obj "$out/app.ava" "$out/app.o"
./ava link "$out/app.o" "$out/api.o" "$out/scanner"
```

On Linux x86-64 the first four executables return 42. The [scanner client](client/app.ava) checks the count and the first unused slot before returning 6.

```sh
for name in read original recompiled visit scanner; do
    chmod +x "$out/$name"
    status=0
    "$out/$name" || status=$?
    echo "$name returned $status"
done
```

## Can we rename a contextual parameter?

Keep the scanner client object. In a temporary copy of the provider, change the public role from `out` to `dst`. The private `scan` still expects `out`, so forward the loan explicitly. Use the same `d` and `out` directories as above.

```sh
sed '/^pub fn scan5/,$d' "$d/provider/scanner.ava" > "$out/renamed.ava"
cat >> "$out/renamed.ava" <<'AVA'
pub fn scan5(input: &[5]u8) -> Result[void, ScanError] with (dst: &mut Scanner) {
    scan(input) with (out = dst)
}
AVA
./ava emit obj "$out/renamed.ava" "$out/new.o" --as-library --module acme.scan
./ava link "$out/app.o" "$out/new.o" "$out/stale-scanner"
```

The link fails. The client expects `out` and the provider offers `dst`, although the address still travels in `rsi`. Now point the original source at the new interface. The checker should report an unknown contextual parameter named `out`.

```sh
sed 's/api\.ava/new.ava/' "$out/app.ava" > "$out/stale.ava"
./ava check "$out/stale.ava"
```

Change the argument name and rebuild the client.

```sh
sed 's/out =/dst =/' "$out/stale.ava" > "$out/fixed.ava"
./ava emit obj "$out/fixed.ava" "$out/fixed.o"
./ava link "$out/fixed.o" "$out/new.o" "$out/updated"
```

On Linux x86-64, the repaired client should return 6 again.

```sh
chmod +x "$out/updated"
status=0
"$out/updated" || status=$?
echo "$status"
```
