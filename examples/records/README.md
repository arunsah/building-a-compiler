# Passing a C record by value

From the companion root, build the compiler and run the checks.

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava eval examples/records/point.ava
./ava show asm examples/records/point.ava --as-library
sh examples/records/check.sh
```

The interpreter returns 42. Try changing the direction of both adjustments. The sum stays at 42. The field checks and the C caller catch the mistake.

| Example | What to inspect |
| --- | --- |
| [Point](point.ava) | Two signed fields arrive in one word. The adjustment arrives in the next. |
| [Two more crossings](extra.ava) | [A C caller and callee](extra.c) check a pair in xmm0 and xmm1 before exhausting the registers, then send two signed integers through a nested call. |
| [Bridge](bridge.ava) | The nested stamp and a double use separate register banks. An indirect call reverses those classes. A three-double argument goes on the stack. |
| [Pressure](pressure.ava) | The pair spills as a whole. The next scalar still takes r9 or xmm7. |
| [Tail](tail.ava) | The caller reserves three words for the input. The output occupies exactly 17 bytes. |

To run the [smallest C caller](point.c) independently on Linux x86-64, use

```sh
./ava emit obj examples/records/point.ava point.o --as-library
cc -std=c17 -Wall -Wextra -Werror -pedantic -no-pie examples/records/point.c point.o -o point
./point
```

Expect `(2, 40)`. The [second caller](extra.c) checks that `swap_doubles` sends (−2.5, 44.25) back in reverse order. Compare the register inputs with the stack placement in `float_pressure`.

The [script](check.sh) runs the layout tests, checks invalid declarations and emits Linux x86-64 ELF objects and assembly. On Linux x86-64 it also runs the [independent C definitions](control.c) at two optimisation levels and links the printed assembly separately. [A tiny assembly caller](tail.S) checks the returned address and lets C observe the seven guard bytes. C assertions must be enabled.

Use matching natural C layouts and exact scalar widths. Mark every record in a nested declaration with `@repr("c")`. The supported fields are 8–64 bit integer types accepted by the C boundary, `usize`, `f32`, `f64`, supported data pointers and compatible records. A pointer may ultimately refer to an accepted integer, `bool`, a marked C record or an opaque C declaration. The earlier pointer subset still excludes `*f32` and `*f64`. Boolean fields, arrays, unions, packed structures, bit fields and variadic calls fall outside this subset. Keep owned or constrained data on the Ava side. A pointer field copies its address and leaves the original storage and its lifetime unchanged.
