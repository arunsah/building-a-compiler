# Formatting and console output

From the repository root, build the compiler as in [Text in Ava](../text/README.md).
Run `sh examples/formatting/check.sh`. On a Linux x86-64 host this also compares
stdout, stderr and process status. On other hosts the compiler emits the same
Linux executables. The pure examples run in the interpreter on either host.

| Question | Try | Observe |
| --- | --- | --- |
| Who sees the original error? | [display](display.ava) | The concrete sink rejects output after three bytes. |
| When can an owner retire? | [adapter](adapter.ava), [siblings](siblings.ava), [cleanup](cleanup.ava) | Compare one loan through two calls with two independent loans. |
| What does an empty pack contribute? | [arity](arity.ava), [packs](packs.ava) | No positions. A single unit still contributes one. |
| When do arguments execute? | [order](order.ava), [console](console.ava) | The counter reaches three. Compare the two streams separately. |
| Can a template be saved? | [saved](saved.ava), [typed](typed.ava), [capture](capture.ava) | The value 10 prints twice even after reassignment. |
| What happens when capture fails? | [interrupted](interrupted.ava) | The first grant retires. The third request never occurs. |
| What is safe to show? | [debug](debug.ava) | Inspect a nested record and redact its password. |

```sh
./ava run examples/formatting/packs.ava
./ava show ir examples/formatting/order.ava
./ava build examples/formatting/debug.ava /tmp/ava-debug
# Linux x86-64
chmod +x /tmp/ava-debug
/tmp/ava-debug
```

The two .invalid files are deliberate checker tests. Continue with
[owning the result](../strings/README.md).
