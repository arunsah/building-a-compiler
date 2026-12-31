# Who writes the answer?

Run these commands in the companion root.

```sh
./ava run examples/console/hello.ava
printf '21\n' | ./ava run examples/console/double.ava
printf '2 café\n' | ./ava run examples/console/lines.ava
./ava eval examples/formatting/order.ava
sh examples/console/check.sh
```

The first program prints a greeting, the second prints 42, and the third keeps the space between 2 and café. Try `2x` in the second program. It returns status 1 with no output. The fourth program prints `1 2 3` and the evaluator adds a separate line containing 3.

[Window](window.ava) reads two bytes into the middle of a five-byte array and checks the untouched cells. [The embedded driver](services.c) runs the programs again with a one-byte quota, an interrupted request and other scripted replies. It also checks that a failed output shortcut leaves the driver available for the next invocation. The script runs the generated executables as well on Linux x86-64. See [the stream tests](../formatting/check-streams.sh) for separate stdout and stderr comparisons.
