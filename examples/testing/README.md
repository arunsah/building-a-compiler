# Which checks did we select?

Run the commands from the repository root. This checkpoint supports discovery with `--list`. It parses the cases without type-checking, executing or timing their bodies. Empty bodies in the [math directory](math/) make the selection rules easy to see.

## Can the sum hide a mistake?

```sh
./ava run examples/testing/decimal.ava
```

[decimal.ava](decimal.ava) reuses [Lesson 30's decoder](../outcomes/libraries/digits.ava). Swap the arguments in `example`. The sum stays 4950 because reversing digits rearranges the same 100 answers. Replace `total()` in `main` with `first_mismatch()` to see the first wrong input.

| Arguments to decode | Sum | First mismatch |
| --- | ---: | ---: |
| `n / 10, n % 10` | 4950 | -1 |
| `n % 10, n / 10` | 4950 | 1 |

For another example compare [adding three observations](../outcomes/constructors/copy.ava) with [checking each one](../outcomes/records/operations.ava). Exchange the two constructors passed to `map_err` in both programs. The first still returns 42 and the second reports 1.

## Which declarations belong to the application?

```sh
./ava test examples/testing/decimal.ava --list
./ava run examples/testing/names.ava
./ava show ir examples/testing/names.ava
./ava test examples/testing/names.ava --list
./ava bench examples/testing/names.ava --list
```

The decimal file contains a private helper and a test with an explicit result. In [names.ava](names.ava) the application returns 42. Its IR contains only `test`, `bench` and `main`. Both listings show "ordinary identifiers", once as a test and once as a benchmark. Try duplicating the test in the same file to see both declaration locations.

## Which files supply the cases?

```sh
./ava test examples/testing/math --list
./ava test examples/testing/math --list --exact "answer twice"
./ava bench examples/testing/math --list
./ava test examples/testing/math --list --exact two
```

| Selection | Count | Files in listing order |
| --- | ---: | --- |
| All tests | 5 | [arithmetic](math/arithmetic.ava) twice, [extra](math/extra.ava) once, [geometry](math/geometry.ava) twice |
| Exact test label "answer twice" | 2 | arithmetic, geometry |
| All benchmarks | 2 | arithmetic, geometry |
| Exact test label "two" | 1 | extra |

Both arithmetic and extra import [helpers](math/internal/helpers.ava). The directory command selects only immediate Ava files. The two public functions named `answer` remain in their own modules. A folder import would try to combine both names.

```sh
./ava test examples/testing/math/internal --list
./ava test examples/testing/math --list --filter answer
./ava test examples/testing/math/geometry.ava --list --exact answer
./ava test examples/testing/tests --list
./ava run examples/testing/tests/client.ava
```

The first command finds the helper's own test. The substring filter finds four tests. The single-file exact match finds one. Filters are case-sensitive and mutually exclusive. An empty selection exits with status 2.

The [separate client](tests/client.ava) lists only "public answer" and its ordinary entry point returns 42. It uses a public function, while a test beside a private helper can use that helper directly.
