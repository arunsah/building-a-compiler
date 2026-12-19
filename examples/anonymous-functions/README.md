# Anonymous functions · Lesson 24

Run these commands from the repository root. Each file is a complete program. Start with explicit parameter and result types, then see [which annotations you can leave out](#where-does-x-get-its-type). The listings use `--no-prelude` to keep the function indices easy to compare.

## Who chooses the operation?

```sh
cc -std=c17 -Wall -Wextra ava.c -o ava
dir=examples/anonymous-functions
./ava show ir examples/function-types/apply.ava --no-prelude
./ava show ir "$dir/literal.ava" --no-prelude
./ava run "$dir/literal.ava" --no-prelude
```

Compare [the named version](../function-types/apply.ava) with [the literal](literal.ava). In `main`, `function @double` becomes `function @lambda.1`. The instructions inside `apply` stay the same. Its indirect call passes 21 to the function and receives 42.

```sh
./ava show ast "$dir/two.ava" --no-prelude
./ava show names "$dir/two.ava" --no-prelude
./ava run "$dir/two.ava" --no-prelude
```

In [two.ava](two.ava) the parser finishes both literals before it finishes `main`. Look for indices 1 and 2 in the tree. The module lists only `apply` at 0 and `main` at 3. Both operations have type `fn(i32) -> i32`. The first returns 42 and the second returns 31, giving 73.

## Which scale is visible?

```sh
./ava show typed "$dir/later.ava" --no-prelude
./ava run "$dir/later.ava" --no-prelude
./ava run "$dir/explicit.ava" --no-prelude
```

In [later.ava](later.ava) the body refers to the module constant `scale`, so the result is 42. Try moving `let scale = 3` above the literal. The nearer declaration now hides the constant and the checker reports a capture. [explicit.ava](explicit.ava) passes 3 as an argument instead. The result is 63.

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
./ava run "$dir/destination.ava" --no-prelude
```

Follow the two loads from `local.0`. The first occurs before the store of the second function. The first call therefore doubles 15, and the second adds 10 to 2.

## Where does x get its type?

Compare [literal.ava](literal.ava) with [inferred.ava](inferred.ava). The first argument of `apply` must have type `fn(i32) -> i32`, so we can write `fn(x) { x * 2 }`. Both programs print 42 and produce identical IR.

```sh
./ava show typed "$dir/inferred.ava" --no-prelude
./ava show ir "$dir/inferred.ava" --no-prelude
./ava run "$dir/inferred.ava" --no-prelude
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
./ava run "$dir/order.ava" --no-prelude
./ava show ir "$dir/independent.ava" --no-prelude
./ava run "$dir/adjust.ava" --no-prelude
```

| Program | What to try | Result |
| --- | --- | ---: |
| [adjust.ava](adjust.ava) | Remove the suffix from `7u8`. The sum now uses `i32`, and the program returns 267. | 11 |
| [independent.ava](independent.ava) | Look for `add.i32`. The local declaration settles the width of the sum before the function returns it. | 260 |
| [locals.ava](locals.ava) | Compare the shift count of type `usize` with the instruction `shl.u8`. | 4 |
| [exits.ava](exits.ava) | Inspect the result types of a function where both branches return and one where a semicolon discards the product. | 42 |
| [factory.ava](factory.ava) | Use `show typed` to find the inner result `i32` and the outer result `fn(i32) -> i32`. | 42 |

## Which constants can a function use?

In [places.ava](places.ava) one function reads a module constant and the other declares its own local constant. They return 42 and 63, giving 105. Try moving `const factor = 3` just outside the anonymous body, into `make_triple`. The checker now reports a capture and points to the enclosing declaration.

[visits.ava](visits.ava) shows why a local constant can have several values. One declaration produces 1, 4 and 9 during compilation. The sum is 14. Try the alternative update in the comment to see all three digits.

In [select.ava](select.ava) only `choose` reads the local constant. It selects one of two bodies. Look for both function references in `main` and check that `choose` has disappeared from the runtime IR. The program returns 105.

```sh
./ava show eval-ir "$dir/select.ava" --no-prelude
./ava show ir "$dir/select.ava" --no-prelude
./ava run "$dir/select.ava" --no-prelude
```

## Who supplies the argument?

| Program | What to look for | Result |
| --- | --- | ---: |
| [scale.ava](scale.ava) | Change the provider of 5 where the function is created. Then change the provider of 2 at the call. Only the latter affects the answer. | 42 |
| [next.ava](next.ava) | The ordinary `var` parameter changes. The caller still owns 41. | 42 |
| [copies.ava](copies.ava) | Each invocation increments its own copy of `scale`. Both products are 42 and the provider remains 1. | 85 |
| [forwarding.ava](forwarding.ava) | The second call changes the provider while evaluating its ordinary argument. The three calls receive 1, 2 and 4. | 102 |
| [unsafe.ava](unsafe.ava) | Form the function value outside an unsafe block. The call through the value and the call inside its body each need their own block. | 42 |

```sh
./ava show typed "$dir/scale.ava" --no-prelude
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
    ./ava run "$dir/$name.ava" --no-prelude
done
```

- [mixed.ava](mixed.ava) calls the same function once in each phase. Change `let b` to `const b`. The final addition of 12 and 30 remains until you also require the sum at compile time.
- [module.ava](module.ava) moves the function value into a module constant. Its runtime IR matches [operation.ava](operation.ava).
- [divider.ava](divider.ava) returns 42. In a scratch copy, change `divide(1)` to `divide(0)`. Compare `check` and `run`. Then bind `const answer = divide(0)` and return `answer` to see when the diagnostic moves to compilation.
