# Tuples across Ava libraries

Run the commands in order from the repository root. Each `--module` build writes an object and an interface beside it. We copy the clients next to those interfaces so their relative imports resolve. A fresh directory keeps generated files out of the examples.

```sh
src=examples/tuple-calls/libraries
out=$(mktemp -d)
mkdir "$out/plain" "$out/default" "$out/jobs" "$out/new" "$out/factory"
```

Build on macOS or Linux. The last step runs the executables on Linux x86-64.

## Does the client know the shape of the pair?

[plain.ava](score/plain.ava) accepts two factors as one argument. [explicit.ava](score/explicit.ava) supplies (2, 4).

```sh
cp "$src/score/explicit.ava" "$out/plain/main.ava"
./ava emit obj "$src/score/plain.ava" "$out/plain/math.o" --as-library --module acme.math --no-prelude
cat "$out/plain/math.ava"
./ava emit obj "$out/plain/main.ava" "$out/plain/main.o" --no-prelude
./ava link "$out/plain/main.o" "$out/plain/math.o" "$out/explicit"
```

Expect 42. The interface uses format 3. Now wrap the first factor in a singleton tuple, as in [nested.ava](score/nested.ava). The same three words still cross the call boundary.

```sh
./ava show link-names "$src/score/plain.ava" --as-library --module acme.math --no-prelude
./ava show link-names "$src/score/nested.ava" --as-library --module acme.math --no-prelude
```

Look for `.t2.i32.i32` and `.t2.t1.i32.i32`. Linking the original caller against the second definition would fail. A client compiled against the second interface must supply `((2,), 4)`.

## Who supplies a missing pair?

In [default.ava](score/default.ava) the private helper computes both factors. Read the generated declaration and find the pair in the [client](score/main.ava) IR.

```sh
cp "$src/score/main.ava" "$out/default/main.ava"
./ava emit obj "$src/score/default.ava" "$out/default/math.o" --as-library --module acme.math --no-prelude
cat "$out/default/math.ava"
./ava show ir "$out/default/main.ava" --no-prelude
./ava emit obj "$out/default/main.ava" "$out/default/main.o" --no-prelude
./ava link "$out/default/main.o" "$out/default/math.o" "$out/default-score"
```

Expect 42 again. The interface contains `(2i32, 4i32)`. Compare the call with the explicit one. Both callers supply a complete pair.

To try a change of default, make a copy of `default.ava` called `"$out/updated.ava"`. In `weights` change `(2, 4)` to `(2, 5)`. Build it in a fresh directory alongside another copy of `main.ava`. Relink the original client object before rebuilding the client against the new interface. Expect 42 after relinking and 43 after recompiling. The next example demonstrates those steps with a function inside the tuple.

## What if the default contains a function?

The [provider](jobs/provider.ava) publishes `twice` because the [caller](jobs/main.ava) needs its address. The ordinary default also contains unit and 20. The contextual default supplies a singleton containing 2.

```sh
cp "$src/jobs/main.ava" "$out/jobs/main.ava"
./ava emit obj "$src/jobs/provider.ava" "$out/jobs/math.o" --as-library --module acme.math --no-prelude
./ava show ir "$out/jobs/main.ava" --no-prelude
./ava emit obj "$out/jobs/main.ava" "$out/jobs/main.o" --no-prelude
./ava link "$out/jobs/main.o" "$out/jobs/math.o" "$out/original"
```

Now [change both defaults](jobs/replacement.ava). Link the old object first, then compile the same source against the new interface.

```sh
cp "$src/jobs/main.ava" "$out/new/main.ava"
./ava emit obj "$src/jobs/replacement.ava" "$out/new/math.o" --as-library --module acme.math --no-prelude
./ava link "$out/jobs/main.o" "$out/new/math.o" "$out/relinked"
./ava emit obj "$out/new/main.ava" "$out/new/main.o" --no-prelude
./ava link "$out/new/main.o" "$out/new/math.o" "$out/rebuilt"
```

| Executable | Callback | Offset | Result |
| --- | --- | ---: | ---: |
| `original` | `twice` | 2 | 42 |
| `relinked` | `twice` | 2 | 42 |
| `rebuilt` | `triple` | 5 | 65 |

The [factory](jobs/factory.ava) can keep `twice` private. It builds the pair inside the library and returns the address to [invoke.ava](jobs/invoke.ava).

```sh
cp "$src/jobs/invoke.ava" "$out/factory/main.ava"
./ava emit obj "$src/jobs/factory.ava" "$out/factory/math.o" --as-library --module acme.math --no-prelude
./ava emit obj "$out/factory/main.ava" "$out/factory/main.o" --no-prelude
./ava link "$out/factory/main.o" "$out/factory/math.o" "$out/invoke"
```

Expect 42. Compare the external names in the two clients with `llvm-readelf -Wr "$out/jobs/main.o"` and `llvm-readelf -Wr "$out/factory/main.o"`. Only the first client refers to `twice`.

## Can three objects share one pair?

Compile [the producer](division/producer.ava) and [the consumer](division/consumer.ava) separately. The [client](division/main.ava) uses each function directly and through a function value.

```sh
cp "$src/division/main.ava" "$out/main.ava"
./ava emit obj "$src/division/producer.ava" "$out/division.o" --as-library --module acme.division --no-prelude
./ava emit obj "$src/division/consumer.ava" "$out/decimal.o" --as-library --module acme.decimal --no-prelude
./ava check "$out/main.ava" --no-prelude
./ava emit obj "$out/main.ava" "$out/main.o" --no-prelude
./ava link "$out/main.o" "$out/division.o" "$out/decimal.o" "$out/linked"
```

Expect 43. Compare with [three-calls.ava](../three-calls.ava), where the evaluator can execute both bodies. To see why the answer alone is insufficient, try [verify.ava](../verify.ava).

## Run the executables on Linux x86-64

If you compiled on another system, copy the output directory to Linux and set `out` to its new path. The values below are the exit statuses of the programmes.

```sh
for name in explicit default-score original relinked rebuilt invoke linked
do
    chmod +x "$out/$name"
    status=0
    "$out/$name" || status=$?
    echo "$name $status"
done
```

```text
explicit 42
default-score 42
original 42
relinked 42
rebuilt 65
invoke 42
linked 43
```
