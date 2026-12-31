# What did main return?

Use the compiler and library from Lesson 61. [Build at the repository root](../../README.md#run-a-program), then try both commands on one file.

```sh
./ava eval examples/execution/wide.ava
code=0
./ava run examples/execution/wide.ava || code=$?
printf 'exit status = %s\n' "$code"
```

The evaluator prints `298` and exits with zero. The application is silent and exits with 42. Only the low byte reaches the shell. Earlier checkpoints through Lesson 60 use `run` to print the value.

| Example | `eval` prints | `run` status | Change to try |
|---|---|---:|---|
| [Original](../return-42.ava) | 42 | 42 | Compare its status with [298](wide.ava). |
| [Negative](negative.ava) | −1 | 255 | Try −2. |
| [Inferred](inferred.ava) | 42 | 42 | Add a semicolon as in [discard](discard.ava). |
| [Discard](discard.ava) | () | 0 | Remove the semicolon. |
| [Unit](unit.ava) | () | 0 | Read the first instructions with `./ava show asm examples/execution/unit.ava`. |
| [Early](early.ava) | 42 | 42 | Compare the [explicit unit](explicit.ava), [comment](comment.ava) and [semicolon](semi.ava) versions. |
| [Multiline](counter.ava) | 42 | 42 | Follow the call after `return`. A newline does not end the expression. |
| [Deferred](defer.ava) | 42 | 42 | Remove the deferred increment. Both calls lose one. |
| [Anonymous](closure.ava) | 42 | 42 | The return ends only the anonymous function. |
| [Provider](provider.ava) | 42 | 42 | Make the arena eight bytes long. The failure path returns −1. |

## Give the program input

```sh
./ava eval examples/execution/arguments.ava -- '' 'two words' --profile λ
AVA_EXPECT='two words' ./ava eval examples/execution/context.ava -- 'two words'
```

Expect `4` and `()`. The second example checks a process argument against the environment. Its helper deliberately divides by zero on a mismatch, making a missed argument visible. Try replacing only the final argument.

## Compare the commands

```sh
sh examples/execution/check.sh
```

The checks use temporary files, save both streams, compare profiles, compile Linux x86-64 executables and run them on that target. A successful unit return records integer zero in a version 1 profile. The evaluator still displays `()`. Try [an integer function returning unit](errors/bad.ava) and [a misplaced return](errors/cleanup.ava). The checker rejects both before a profile can be published.

See [process inputs](../process/README.md), [profiling](../profiles/README.md) and [the language guide](../../README.md#a-short-guide-to-ava).
