# Function values across Ava libraries · Lesson 23, Sections 11–12

Who chooses the callback? In [apply](apply/main.ava) the client supplies a private function. In [defaults](defaults/main.ava) the client obtains a function from the library. In [score](score/main.ava) both objects make a choice.

Run the commands in order from the repository root in one shell. Leave `set -e` off for the two deliberate link failures. Each directory is a separate experiment. Its `math.ava` is the generated interface for `provider.ava` or `first.ava`. The compiler writes fresh files under `$out`. Start with a new temporary directory each time.

```sh
cc -std=c17 -Wall -Wextra ava.c -o ava
dir=examples/function-types/libraries
out=$(mktemp -d)
```

## What has to agree at link time?

Compile the [library](apply/provider.ava) and [client](apply/main.ava) separately. The client only imports `math.ava`. Inspect the link names on each side. Both spell out the type of the operation. The client's private `double` never needs a public name.

```sh
for name in apply roles returns context; do
    src="$dir/$name"
    mkdir "$out/$name"
    ./ava emit obj "$src/provider.ava" "$out/$name/math.o" --as-library --module acme.math --no-prelude
    cmp "$src/math.ava" "$out/$name/math.ava"
    ./ava emit obj "$src/main.ava" "$out/$name/main.o" --no-prelude
    ./ava link "$out/$name/main.o" "$out/$name/math.o" "$out/$name/app"
done
./ava show link-names "$dir/apply/provider.ava" --as-library --module acme.math --no-prelude
./ava show link-names "$dir/apply/main.ava" --no-prelude
./ava show ir "$dir/apply/provider.ava" --as-library --module acme.math --no-prelude
```

| Client | What to follow | Exit status |
| --- | --- | ---: |
| [apply](apply/main.ava) | The caller passes the address of `double` and 21. The library calls through its first parameter. | 42 |
| [roles](roles/main.ava) | `affine` receives 19, scale 2 and bias 4. | 42 |
| [returns](returns/main.ava) | `inside` returns a function that needs `scale`. `outside` uses `scale` to choose a function. Compare the [parentheses](returns/math.ava). | 41 |
| [context](context/main.ava) | The published default, a lexical provider and an explicit argument give 42, 31 and 21. | 94 |

Now replace the [original provider](roles/provider.ava) with [a version that reverses the callback's roles](roles/reversed.ava). The final command should fail. Find the two orders in the expected and provided signatures. Exchanging two `i32` arguments would otherwise silently change the result from 42 to 78.

```sh
./ava emit obj "$dir/roles/reversed.ava" "$out/roles/reversed.o" --as-library --module acme.math --no-prelude
./ava link "$out/roles/main.o" "$out/roles/reversed.o" "$out/roles/mismatch"
```

## Which object supplies the default?

Build both versions of each library. Compile the same client source twice, each time beside the interface it should read. Save the original client object for the second link.

```sh
for name in defaults score aliases; do
    src="$dir/$name"
    dest="$out/$name"
    for version in first second; do
        pair="$dest/$version"
        mkdir -p "$pair"
        ./ava emit obj "$src/$version.ava" "$pair/math.o" --as-library --module acme.math --no-prelude
        cp "$src/main.ava" "$pair/main.ava"
        ./ava emit obj "$pair/main.ava" "$pair/main.o" --no-prelude
    done
    cmp "$src/math.ava" "$dest/first/math.ava"
    ./ava link "$dest/first/main.o" "$dest/first/math.o" "$dest/original"
    ./ava link "$dest/first/main.o" "$dest/second/math.o" "$dest/relinked"
    ./ava link "$dest/second/main.o" "$dest/second/math.o" "$dest/rebuilt"
done
cmp "$out/defaults/first/math.o" "$out/defaults/second/math.o"
cmp "$out/aliases/first/math.ava" "$out/aliases/second/math.ava"
```

| Change | Original | Relinked | Recompiled client |
| --- | ---: | ---: | ---: |
| [Change the default](defaults/second.ava) | 42 | 42 | 31 |
| [Call apply from score as well](score/second.ava) | 84 | 73 | 62 |
| [Replace the function behind a public alias](aliases/second.ava) | 42 | 31 | 31 |

In [defaults](defaults/first.ava) only the interface changes. In [score](score/first.ava) a call inside the library also omits the argument, so the object changes too. In [aliases](aliases/first.ava) both interfaces promise `default_operation`. The existing client gets a different implementation of that name on relinking.

Run these binaries on Linux x86-64. They communicate their result through the exit status.

```sh
for app in "$out"/*/app "$out"/*/original "$out"/*/relinked "$out"/*/rebuilt; do
    chmod +x "$app"
    exit_code=0
    "$app" || exit_code=$?
    printf '%s returned %s\n' "$app" "$exit_code"
done
```

## Which public name can the client use?

A [private selector](defaults/chooser.ava) can choose a public function. Compare its interface with the first version. Follow the default request into a function value in the client's IR. A [local function with the same name](defaults/selective.ava) leaves the choice unchanged.

```sh
./ava show interface "$dir/defaults/chooser.ava" --as-library --module acme.math --no-prelude > "$out/chosen.ava"
cmp "$dir/defaults/math.ava" "$out/chosen.ava"
./ava show eval-ir "$dir/defaults/main.ava" --no-prelude
./ava show ir "$dir/defaults/main.ava" --no-prelude
./ava show ir "$dir/defaults/selective.ava" --no-prelude
```

The [relay](relay/provider.ava) gives both functions new names. Read [its interface](relay/math.ava) to see how the default becomes `twice`. The client calls `invoke` and still links with the original provider alone. Its exit status is 42.

```sh
./ava show interface "$dir/relay/provider.ava" --as-library --module acme.relay --no-prelude > "$out/relay.ava"
cmp "$dir/relay/math.ava" "$out/relay.ava"
./ava build "$dir/relay/main.ava" "$out/defaults/first/math.o" "$out/forwarded" --no-prelude
```

Finally, [remove double](defaults/retired.ava). A client that [supplies identity explicitly](defaults/explicit.ava) still links and returns 21. The last command should fail at the old client's address load for `double`. The library still provides `apply`.

```sh
./ava emit obj "$dir/defaults/retired.ava" "$out/retired.o" --as-library --module acme.math --no-prelude
./ava build "$dir/defaults/explicit.ava" "$out/retired.o" "$out/explicit" --no-prelude
./ava link "$out/defaults/first/main.o" "$out/retired.o" "$out/missing"
```

To run these last two successful builds on Linux x86-64, set the execute bit as before.

```sh
for app in "$out/forwarded" "$out/explicit"; do
    chmod +x "$app"
    exit_code=0
    "$app" || exit_code=$?
    printf '%s returned %s\n' "$app" "$exit_code"
done
```
