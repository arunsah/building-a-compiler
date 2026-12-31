# Which bytes reached main?

From the companion root, run the literal fixture and then the application.

```sh
./ava eval examples/process/fixture/launcher.ava
./ava eval examples/process/score.ava -- source.ava 'two words' '' λ
LINES_PREFIX=app ./ava eval examples/process/argcount.ava -- apple banana application
```

Both launchers score 42. The last command counts two matches. Remove the empty argument from score and the last lookup fails with -4. Compare [direct use](inline.ava) with [invalid UTF-8](raw.ava), [argument counting](argc.ava) and [lookup by exact name](environment.ava).

Run `sh examples/process/views/check.sh` and `sh examples/process/check.sh` to compare ordinary functions, callbacks, linked code and both kinds of process input. [Lesson 61](../execution/README.md) adds unit results to both. Set AVA to choose another compiler. Native execution and the duplicate environment fixture require Linux x86-64.
