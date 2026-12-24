# Arrays across a library boundary

Run these commands from the repository root. Use a fresh directory so the generated interfaces sit beside the clients. The compiler writes Linux x86-64 objects on both macOS and Linux.

```sh
d=examples/arrays/libraries
out=$(mktemp -d)
cp "$d"/client/*.ava "$out/"
./ava test "$d/provider/matmul.ava"
./ava emit obj "$d/provider/matmul.ava" "$out/matrix.o" --as-library --module acme.matrix
cat "$out/matrix.ava"
./ava emit obj "$out/client.ava" "$out/client.o"
./ava link "$out/client.o" "$out/matrix.o" "$out/product"
```

The [provider](provider/matmul.ava) exports one concrete function. Its generic multiplication stays private. The [client](client/client.ava) passes a `[2][3]i32` to a parameter declared as `[2, 3]i32`. Both spellings describe the same type. On Linux x86-64, run the result and inspect its exit status.

```sh
chmod +x "$out/product"
"$out/product"
echo $?
```

The product is `[[58, 64], [139, 154]]`. The client returns 154.

## Which cell would expose a mistake?

Keep the same shell and temporary directory. Make a second client that reads the top-right cell. The [third client](client/check-product.ava) compares the whole product with a known answer and returns zero on success. Compile each client just once.

```sh
sed 's/answer\[1, 1\]/answer[0, 1]/' "$out/client.ava" > "$out/top.ava"
./ava emit obj "$out/top.ava" "$out/top.o"
./ava emit obj "$out/check-product.ava" "$out/check-product.o"
```

Introduce an error in the public wrapper. Compare the generated interfaces, then link the same objects against both providers.

```sh
sed '/^    matmul(left, right)$/c\
    var answer = matmul(left, right)\
    answer[1, 1] += 1\
    answer
' "$d/provider/matmul.ava" > "$out/changed.ava"
./ava emit obj "$out/changed.ava" "$out/altered.o" --as-library --module acme.matrix
cmp "$out/matrix.ava" "$out/altered.ava"
for lib in matrix altered; do
    for name in client top check-product; do
        ./ava link "$out/$name.o" "$out/$lib.o" "$out/$name-$lib"
    done
done
```

On Linux x86-64, capture the status of each executable. Several intentionally return nonzero values.

```sh
for name in client top check-product; do
    for lib in matrix altered; do
        file="$out/$name-$lib"
        chmod +x "$file"
        code=0
        "$file" || code=$?
        echo "$name-$lib returned $code"
    done
done
```

| Client | Original | Altered |
| --- | ---: | ---: |
| Bottom-right cell | 154 | 155 |
| Top-right cell | 64 | 64 |
| Whole product | 0 | 1 |

The interfaces compare equal. Only the bottom-right entry changed, so the top-right observation misses the error. Run `./ava test "$out/changed.ava"` to see the failed provider assertion and both matrices.

## What if the parameter changes shape?

Changing the left parameter to `[3, 2]i32` and adapting the body to transpose it back produces a different symbol. The old client cannot link.

To reproduce the mismatch, keep the private multiplication function and replace the wrapper. Drop the original main and tests because they still call the old signature.

```sh
sed '/^pub fn product/,$d' "$d/provider/matmul.ava" > "$out/transposed.ava"
cat >> "$out/transposed.ava" <<'AVA'
pub fn product(left: [3, 2]i32, right: [3, 2]i32) -> [2, 2]i32 {
    let rows: [2, 3]i32 = [
        [left[0, 0], left[1, 0], left[2, 0]],
        [left[0, 1], left[1, 1], left[2, 1]],
    ]
    matmul(rows, right)
}
AVA
./ava emit obj "$out/transposed.ava" "$out/replacement.o" --as-library --module acme.matrix
./ava link "$out/client.o" "$out/replacement.o" "$out/wrong"
```

The last command should report that the client expects `[2][3]i32` and the replacement provides `[3][2]i32`.

## Who supplies the default?

```sh
./ava emit obj "$d/provider/cell.ava" "$out/grid.o" --as-library --module acme.grid
./ava show link-names "$out/read.ava"
./ava emit obj "$out/read.ava" "$out/read.o"
./ava link "$out/read.o" "$out/grid.o" "$out/read"
```

The [caller](client/read.ava) supplies 2 and the [provider](provider/cell.ava) adds it to 40. Change the default to 9 and rebuild in a fresh directory. Relinking the old caller gives 42. Recompiling the caller gives 49. The symbol contains `.arr2.arr3.u8` in both builds.

## Which declarations cross the boundary?

Use a separate directory for each pair. Each linked executable returns 42.

```sh
for pair in tile:grid palette:colors; do
    name=${pair%:*}
    lib=${pair#*:}
    out=$(mktemp -d)
    cp "$d/client/$name.ava" "$out/"
    ./ava emit obj "$d/provider/$name.ava" "$out/$lib.o" --as-library --module "acme.$lib"
    cat "$out/$lib.ava"
    ./ava emit obj "$out/$name.ava" "$out/$name.o"
    ./ava link "$out/$name.o" "$out/$lib.o" "$out/app"
done
```

* [Matrix](provider/tile.ava) retains its symbolic dimensions. The [client](client/tile.ava) imports it as `Tile`. The public function's third argument to `Matrix` is evaluated to `3usize`. Changing only the final Boolean argument to `false` breaks the old link even though the layout stays the same.
* [Palette](provider/palette.ava) supplies an array field default, an associated array constant and an array of padded records as a parameter default. The [client](client/palette.ava) reads both arrays and calls `sum()`. Inspect the interface to see the two records reconstructed field by field.
