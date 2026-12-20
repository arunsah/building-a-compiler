# Keeping two values together

In [Lesson 24](../anonymous-functions/decimal.ava) we used two names to reconstruct 43. In [parts.ava](parts.ava) we keep the same two integers in one value. Which field supplies the tens digit?

Run these commands from the repository root with the compiler built from this checkpoint.

```sh
./ava show ast examples/tuples/parts.ava
./ava show ast examples/tuples/select.ava
./ava show calls examples/tuples/nested.ava
```

In [select.ava](select.ava), read the tree for `parts.1.0` from the name outwards. The first selection gives us `(10,)`. The second gives us `10`. Try removing the comma after `10` and use `show calls` to check the programme. Which selection fails?

## Where does the function get its type?

| Compare | What to look for |
| --- | --- |
| [shapes.ava](shapes.ava) | Compare `()`, `(42)`, `(42,)` and `((),)` in the syntax tree. |
| [job.ava](job.ava) and [inferred.ava](inferred.ava) | Move the type annotation from the pair to the parameter. Both calls have the same signature. |
| [callbacks.ava](callbacks.ava) | Two fields hold different functions with the same type. The inner call supplies the argument of the outer call. |
| [widths.ava](widths.ava) | The annotation on the pair determines the width of the first addition. |
| [nested.ava](nested.ava) | The first field expects a function taking a `u8`. Only one of the two additions supplies that type. |

For `nested.ava`, the checker reports the call at the opening parenthesis.

```text
module 0  7:23  <expression> -> indirect fn(u8) -> u8
```

Replace `job.0(job.1.0)` with `job.0(job.1.1)` and repeat the last command. The checker can reject the `i32` argument before evaluating either addition.

At the end of Section 4, `show calls` runs the checker and prints one entry per call. A programme with no calls can succeed silently. The commands `check`, `show typed` and `run` also prepare IR. For these examples they stop at `tuple lowering is not implemented yet`.
