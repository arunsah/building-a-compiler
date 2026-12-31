# Relink the same image client

From the checkout, build each replacement under the same published module name. Keep the generated interfaces and the copied clients together in a fresh directory.

```sh
d=examples/views/libraries
out=$(mktemp -d)
cp "$d"/client/*.ava "$out/"
for name in image renamed bonus swapped independent visit
do
    ./ava emit obj "$d/provider/$name.ava" "$out/$name.o" --as-library --module acme.image
done
cat "$out/image.ava"
./ava emit obj "$out/main.ava" "$out/main.o"
for name in image renamed bonus
do
    ./ava link "$out/main.o" "$out/$name.o" "$out/run-$name"
done
```

The [client](client/main.ava) imports the original interface once. Format 9 records both repeated dimensions. The input and output have different strides and share the same shape. On Linux x86-64, run the three executables.

```sh
for name in image renamed bonus
do
    chmod +x "$out/run-$name"
    result=0
    "$out/run-$name" || result=$?
    echo "$name returned $result"
done
```

Expect 42, 42 and 43. [Renaming both dimensions](provider/renamed.ava) preserves their relationships. [Adding one to the returned sum](provider/bonus.ava) changes the result without changing the signature.

Try each incompatible replacement separately. Both commands should fail.

```sh
./ava link "$out/main.o" "$out/swapped.o" "$out/bad-swap"
./ava link "$out/main.o" "$out/independent.o" "$out/bad-independent"
```

The [transposed output](provider/swapped.ava) requires `[d1?, d0?]`. The [independent output](provider/independent.ava) accepts `[d2?, d3?]`. The original client expects `[d0?, d1?]` in both positions. Use `readelf -rW "$out/main.o"` to find the single relocation for `brighten`.

## A square image can conceal a transposition

The [square client](client/square.ava) checks a total of 14, then returns the pixel at row zero, column one. A two-by-two image satisfies both contracts. Compile the client separately against each interface to observe the difference.

```sh
./ava emit obj "$out/square.ava" "$out/square.o"
./ava link "$out/square.o" "$out/image.o" "$out/normal"
sed 's/image\.ava/swapped.ava/' "$out/square.ava" > "$out/transpose.ava"
./ava emit obj "$out/transpose.ava" "$out/transpose.o"
./ava link "$out/transpose.o" "$out/swapped.o" "$out/transposed"
```

On Linux x86-64, give both files execute permission. Expect exit status 3 from `normal` and 4 from `transposed`. Now try changing the input to three rows while keeping the output at three rows and two columns. Only the original interface accepts those shapes.

## Which calls can the interpreter execute?

```sh
./ava eval "$out/rejected.ava"
./ava eval "$out/main.ava"
```

The [short frame](client/rejected.ava) returns 42. Shape validation rejects the call before it reaches the external function. The second program also tries a valid frame, so the interpreter reports that the external call requires native execution.

Does the short frame still need a provider when linked? Inspect the object with GNU `readelf` or LLVM’s `llvm-readelf`.

```sh
./ava emit obj "$out/rejected.ava" "$out/rejected.o"
reader=$(command -v llvm-readelf || command -v readelf)
"$reader" -rW "$out/rejected.o" | grep brighten
./ava link "$out/rejected.o" "$out/image.o" "$out/run-rejected"
```

The constant evaluation of `probe(2)` finishes without entering `brighten`. The runtime version of `render` still contains a call for matching shapes. Its relocation requires a definition even though this input skips the call.

## A callback with its own dimensions

```sh
./ava emit obj "$out/callback.ava" "$out/callback.o"
./ava link "$out/callback.o" "$out/visit.o" "$out/run-callback"
```

[visit](provider/visit.ava) shares its row count with a contextual parameter. The [callback](client/callback.ava) has its own dimension name and checks the same relationship. Expect exit status 42 from the Linux executable.

On Linux x86-64, run both clients. Each should return 42.

```sh
for name in rejected callback
do
    chmod +x "$out/run-$name"
    result=0
    "$out/run-$name" || result=$?
    echo "$name returned $result"
done
```
