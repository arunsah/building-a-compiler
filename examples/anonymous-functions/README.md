# Anonymous functions · Lesson 24

Run these commands from the repository root. The files in this directory run on their own. The subdirectories pair clients with separately compiled libraries. Start with explicit parameter and result types, then see [which annotations you can leave out](#where-does-x-get-its-type). The listings use `--no-prelude` to keep the function indices easy to compare.

## Who chooses the operation?

```sh
cc -std=c17 -Wall -Wextra ava.c -o ava
dir=examples/anonymous-functions
./ava show ir examples/function-types/apply.ava --no-prelude
./ava show ir "$dir/literal.ava" --no-prelude
./ava eval "$dir/literal.ava" --no-prelude
```

Compare [the named version](../function-types/apply.ava) with [the literal](literal.ava). In `main`, `function @double` becomes `function @lambda.1`. The instructions inside `apply` stay the same. Its indirect call passes 21 to the function and receives 42.

```sh
./ava show ast "$dir/two.ava" --no-prelude
./ava show names "$dir/two.ava" --no-prelude
./ava eval "$dir/two.ava" --no-prelude
```

In [two.ava](two.ava) the parser finishes both literals before it finishes `main`. Look for indices 1 and 2 in the tree. The module lists only `apply` at 0 and `main` at 3. Both operations have type `fn(i32) -> i32`. The first returns 42 and the second returns 31, giving 73.

## Which scale is visible?

```sh
./ava show typed "$dir/later.ava" --no-prelude
./ava eval "$dir/later.ava" --no-prelude
./ava eval "$dir/explicit.ava" --no-prelude
./ava eval "$dir/default-scope.ava" --no-prelude
```

In [later.ava](later.ava) the body refers to the module constant `scale`, so the result is 42. Try moving `let scale = 3` above the literal. The nearer declaration now hides the constant and the Lesson 24 checker reports a capture. From [Lesson 43](../closures/README.md) the literal saves 3 and the program returns 63. [explicit.ava](explicit.ava) passes 3 as an argument instead. The result is 63.

In [default-scope.ava](default-scope.ava), `apply(3)` still returns 42. The parameters of `apply` enter scope in its body. When the checker resolves `scale` in the default argument, it finds the module constant 2. Try changing only the argument 3, then only the constant.

## When does the call happen?

| Program | What to look for | Result |
| --- | --- | ---: |
| [saved.ava](saved.ava) | Bind the function to `twice` and call it later. | 42 |
| [immediate.ava](immediate.ava) | Group the literal and call it immediately. Compare its IR with the saved version. | 42 |
| [nested.ava](nested.ava) | The first call returns a function. The second calls it after the first has returned. | 42 |
| [unit.ava](unit.ava) | The middle argument increments `x` between two reads. The call receives 40, `()` and 2. | 42 |
| [destination.ava](destination.ava) | Evaluating the first argument changes which function the next call will use. | 42 |

```sh
./ava show calls "$dir/nested.ava" --no-prelude
./ava show ir "$dir/destination.ava" --no-prelude
./ava eval "$dir/destination.ava" --no-prelude
```

Follow the two loads from `local.0`. The first occurs before the store of the second function. The first call therefore doubles 15, and the second adds 10 to 2.

## Where does x get its type?

Compare [literal.ava](literal.ava) with [inferred.ava](inferred.ava). The first argument of `apply` must have type `fn(i32) -> i32`, so we can write `fn(x) { x * 2 }`. Both programs print 42 and produce identical IR.

```sh
./ava show typed "$dir/inferred.ava" --no-prelude
./ava show ir "$dir/inferred.ava" --no-prelude
./ava eval "$dir/inferred.ava" --no-prelude
```

Try moving the literal into `let double = fn(x) { x * 2 }`. The binding supplies no signature. A later call cannot fill in the missing type. Write either `let double: fn(i32) -> i32 = fn(x) { x * 2 }` or `let double = fn(x: i32) { x * 2 }`.

| Program | Where the type comes from | Result |
| --- | --- | ---: |
| [widths.ava](widths.ava) | Two typed bindings give the same body different widths. The program checks that doubling 200 gives 144 and 400. | 42 |
| [via.ava](via.ava) | An indirect call, a typed binding and a reassignment supply the expected signatures. | 95 |
| [defaults.ava](defaults.ava) | The parameter type applies to the default and to the replacement passed by the caller. | 73 |
| [roles.ava](roles.ava) | The signature supplies the types of `x`, `scale` and `bias`. Keep the contextual roles in the declared order. | 42 |
| [choose.ava](choose.ava) | The result type of `choose` reaches both branches. Change both occurrences of `u8` in that signature to `i32` to get 610. | 354 |

## Can moving a return change the answer?

In [order.ava](order.ava), each function returns a byte on one path and `250 + 10` on the other. Find both `add.u8` instructions. The true cases each produce 4 and the false cases each produce 7, giving 22.

```sh
./ava show ir "$dir/order.ava" --no-prelude
./ava eval "$dir/order.ava" --no-prelude
./ava show ir "$dir/independent.ava" --no-prelude
./ava eval "$dir/adjust.ava" --no-prelude
```

| Program | What to try | Result |
| --- | --- | ---: |
| [adjust.ava](adjust.ava) | Remove the suffix from `7u8`. The sum now uses `i32`, and the program returns 267. | 11 |
| [independent.ava](independent.ava) | Look for `add.i32`. The local declaration settles the width of the sum before the function returns it. | 260 |
| [locals.ava](locals.ava) | Compare the shift count of type `usize` with the instruction `shl.u8`. | 4 |
| [exits.ava](exits.ava) | Inspect the result types of a function where both branches return and one where a semicolon discards the product. | 42 |
| [factory.ava](factory.ava) | Use `show typed` to find the inner result `i32` and the outer result `fn(i32) -> i32`. | 42 |

## Which constants can a function use?

In [places.ava](places.ava) one function reads a module constant and the other declares its own local constant. They return 42 and 63, giving 105. Try moving `const factor = 3` just outside the anonymous body, into `make_triple`. The Lesson 24 checker reports a capture and points to the enclosing declaration. The explicit function address result still matters in [Lesson 43](../closures/README.md).

[visits.ava](visits.ava) shows why a local constant can have several values. One declaration produces 1, 4 and 9 during compilation. The sum is 14. Try the alternative update in the comment to see all three digits.

In [select.ava](select.ava) only `choose` reads the local constant. It selects one of two bodies. Look for both function references in `main` and check that `choose` has disappeared from the runtime IR. The program returns 105.

```sh
./ava show eval-ir "$dir/select.ava" --no-prelude
./ava show ir "$dir/select.ava" --no-prelude
./ava eval "$dir/select.ava" --no-prelude
```

## Who supplies the argument?

| Program | What to look for | Result |
| --- | --- | ---: |
| [scale.ava](scale.ava) | Change the provider of 5 where the function is created. Then change the provider of 2 at the call. Only the latter affects the answer. | 42 |
| [grouped.ava](grouped.ava) | Follow the closing parenthesis of the result type. Outside it, `with` belongs to the factory. Inside it, `with` belongs to the returned function. | 105 |
| [next.ava](next.ava) | The ordinary `var` parameter changes. The caller still owns 41. | 42 |
| [copies.ava](copies.ava) | Each invocation increments its own copy of `scale`. Both products are 42 and the provider remains 1. | 85 |
| [forwarding.ava](forwarding.ava) | The second call changes the provider while evaluating its ordinary argument. The three calls receive 1, 2 and 4. | 102 |
| [unsafe.ava](unsafe.ava) | Form the function value outside an unsafe block. The call through the value and the call inside its body each need their own block. | 42 |

```sh
./ava show typed "$dir/scale.ava" --no-prelude
./ava eval "$dir/grouped.ava" --no-prelude
./ava show ir "$dir/forwarding.ava" --no-prelude
```

Find the two `forward` entries in the checked tree of `scale.ava`. In `forwarding.ava`, follow the store and subsequent load of `local.0` in `main` just before the second indirect call.

## When does the multiplication run?

All three programs below return 42. Compare the evaluation listings first, then count the function bodies in the runtime listings.

| Program | Required during compilation | Bodies in runtime IR |
| --- | --- | --- |
| [runtime.ava](runtime.ava) | Neither call | `main`, `make_double`, `lambda.0` |
| [operation.ava](operation.ava) | Obtain the function | `main`, `lambda.0` |
| [answer.ava](answer.ava) | Obtain the function and call it | `main` |

```sh
for name in runtime operation answer
do
    ./ava show eval-ir "$dir/$name.ava" --no-prelude
    ./ava show ir "$dir/$name.ava" --no-prelude
    ./ava eval "$dir/$name.ava" --no-prelude
done
```

- [mixed.ava](mixed.ava) calls the same function once in each phase. Change `let b` to `const b`. The final addition of 12 and 30 remains until you also require the sum at compile time.
- [module.ava](module.ava) moves the function value into a module constant. Its runtime IR matches [operation.ava](operation.ava).
- [divider.ava](divider.ava) returns 42. In a scratch copy, change `divide(1)` to `divide(0)`. Compare `check` and `run`. Then bind `const answer = divide(0)` and return `answer` to see when the diagnostic moves to compilation.

## Where is the address saved?

Compare [operation.ava](operation.ava) with [runtime.ava](runtime.ava). In the first program `main` obtains the address directly. In the second it saves the address returned by `make_double`. The callback can reuse the factory's frame because `main` has its own copy.

```sh
./ava show asm "$dir/operation.ava" --no-prelude
./ava show asm "$dir/runtime.ava" --no-prelude
./ava show asm "$dir/compose.ava" --no-prelude
./ava eval "$dir/compose.ava" --no-prelude
```

In [compose.ava](compose.ava), find the calls through `[rbp - 8]` and `[rbp - 16]`. The first doubles 16. The second adds ten to 32 and returns 42.

[division.ava](division.ava) returns 42. In a scratch copy, change the divisor from 1 to 0, then change `true` to `false`. The error moves to the other division. The two callers stay the same because `make_divider` returned before the error.

## Which object supplies the address?

Start at the repository root with a freshly built `./ava`. Keep the same shell for the remaining examples. Use a fresh output directory each time. Copy each library client beside its generated `math.ava` so that `import "./math.ava"` finds the right interface. You can build on macOS or Linux. Run the resulting executables on x86-64 Linux.

```sh
dir=examples/anonymous-functions
out=$(mktemp -d)
mkdir "$out/library"
./ava eval "$dir/library/source.ava" --no-prelude
./ava emit obj "$dir/library/provider.ava" "$out/library/math.o" \
    --as-library --module acme.math --no-prelude
cp "$dir/library/main.ava" "$out/library/"
./ava emit obj "$out/library/main.ava" "$out/library/main.o" --no-prelude
./ava link "$out/library/main.o" "$out/library/math.o" "$out/library/app"
chmod +x "$out/library/app"
```

[The source client](library/source.ava) evaluates the factory during compilation and prints 42. [The separate client](library/main.ava) calls [the library](library/provider.ava) twice through `apply`. The first operation comes from the factory. The second comes from the client. Run `"$out/library/app"` and immediately type `echo "$?"` to see the exit status of 73 (42 + 31).

Use `llvm-readelf -rs "$out/library/main.o" "$out/library/math.o"` (or `readelf -Wrs` on Linux). Both objects define a local `__ava_0_fn`. The client has three call relocations, one for `make_double` and two for `apply`.

## Does C need a public name?

[The first client](c/main.ava) passes an anonymous function to [the same C provider as Lesson 23](../function-types/callbacks/pass/apply.c). [The second](c/byte.ava) receives −2 from [byte.c](c/byte.c). The `abi "c"` prefix tells Ava how the caller passes the argument. Both executables return 42.

On x86-64 Linux use `cc` below. On macOS replace each C compilation's `cc` with `clang --target=x86_64-linux-gnu`.

```sh
cc -O2 -ffreestanding -fno-asynchronous-unwind-tables -fno-optimize-sibling-calls \
    -c examples/function-types/callbacks/pass/apply.c -o "$out/apply.o"
cc -O2 -ffreestanding -fno-asynchronous-unwind-tables -fno-optimize-sibling-calls \
    -c "$dir/c/byte.c" -o "$out/byte.o"
./ava emit obj "$dir/c/main.ava" "$out/main.o" --no-prelude
./ava emit obj "$dir/c/byte.ava" "$out/entry.o" --no-prelude
./ava link "$out/main.o" "$out/apply.o" "$out/callback"
./ava link "$out/entry.o" "$out/byte.o" "$out/byte"
chmod +x "$out/callback" "$out/byte"
./ava show asm "$dir/c/byte.ava" --no-prelude
```

Look for `movsx rax, al` before the parameter store. The C entry reconstructs the signed value from the low byte. Run `"$out/callback"` and `"$out/byte"`, checking the exit status after each. The Ava interpreter has no body for either C function.

## Who chooses the default?

Compile [one client](omitted/main.ava) against three interfaces. The source always says `math.apply()`. Compare the arguments in the IR.

```sh
for name in named changed wrapper
do
    dest="$out/$name"
    mkdir "$dest"
    ./ava emit obj "$dir/omitted/$name.ava" "$dest/math.o" \
        --as-library --module acme.math --no-prelude
    cp "$dir/omitted/main.ava" "$dest/"
    ./ava show ir "$dest/main.ava" --no-prelude
    ./ava emit obj "$dest/main.ava" "$dest/main.o" --no-prelude
    ./ava link "$dest/main.o" "$dest/math.o" "$dest/app"
    chmod +x "$dest/app"
done
./ava link "$out/named/main.o" "$out/changed/math.o" "$out/relinked"
chmod +x "$out/relinked"
```

| Executable | Who supplies the operation? | Exit status |
| --- | --- | ---: |
| `$out/named/app` | The client passes [double](omitted/named.ava). | 42 |
| `$out/changed/app` | The recompiled client passes [add_ten](omitted/changed.ava). | 31 |
| `$out/relinked` | The old client still requests `double`. The changed library retains it. | 42 |
| `$out/wrapper/app` | The [wrapper](omitted/wrapper.ava) passes its private literal to `apply_with`. | 42 |

The wrapper's `apply` takes zero parameters. It needs a newly compiled client. To bypass a default altogether, [supply a literal explicitly](omitted/explicit.ava). The same object works with both one-parameter versions and returns 63.

```sh
cp "$dir/omitted/explicit.ava" "$out/named/"
./ava emit obj "$out/named/explicit.ava" "$out/explicit.o" --no-prelude
./ava link "$out/explicit.o" "$out/named/math.o" "$out/triple"
./ava link "$out/explicit.o" "$out/changed/math.o" "$out/triple-relinked"
chmod +x "$out/triple" "$out/triple-relinked"
```

What if the library [removes `double`](omitted/removed.ava)? Try the same object that supplies its own callback.

```sh
mkdir "$out/removed"
./ava emit obj "$dir/omitted/removed.ava" "$out/removed/math.o" \
    --as-library --module acme.math --no-prelude
./ava link "$out/explicit.o" "$out/removed/math.o" "$out/triple-removed"
chmod +x "$out/triple-removed"
```

`$out/triple-removed` still returns 63. Now try `./ava link "$out/named/main.o" "$out/removed/math.o" "$out/missing"`. Expect a link error for `double`. The old client took its address when it supplied the default, even though the source only mentions `apply`.

## Does a direct call save work?

Compare [direct.ava](direct.ava), [immediate.ava](immediate.ava) and [saved.ava](saved.ava). All three double 21. Which versions put the address of the function in a stack slot?

```sh
for name in direct immediate saved
do
    ./ava show ir "$dir/$name.ava" --no-prelude
    ./ava show asm "$dir/$name.ava" --no-prelude
done
./ava show ir "$dir/shared.ava" --no-prelude
./ava eval "$dir/effect.ava" --no-prelude
```

The named call goes straight to `double`. Both literal versions save the address and call through it. In [shared.ava](shared.ava), find both uses of `%0` in `main`. Even if we called the first operation directly, we would still need its address to pass to `apply`.

[effect.ava](effect.ava) tests a different change. What if we substituted the argument wherever the body reads `x`? We would increment `n` twice and add 21 to 22. Evaluating the argument once gives the correct result of 42.

## Keeping two answers

[decimal.ava](decimal.ava) applies division and remainder to 43, then reconstructs the original number from 4 and 3. Try changing both inputs to 57. Which two results would you keep together?

```sh
./ava eval "$dir/decimal.ava" --no-prelude
```
