# avadoc

Use the compiler from Lesson 67 or later. From the repository root, build `./ava` as described in the [quick reference](../../README.md#run-a-program).

```sh
./ava run tools/avadoc/main.ava -- check README.md
./ava run tools/avadoc/main.ava -- test README.md --id start
./ava run tools/avadoc/main.ava -- test README.md
./ava run tools/avadoc/main.ava -- guide README.md -o Ava.md
./ava run tools/avadoc/main.ava -- extract README.md -o samples --include-errors
```

On x86-64 Linux you can instead build and run a native tool.

```sh
./ava build tools/avadoc/main.ava avadoc
chmod +x avadoc
./avadoc test README.md --compiler ./ava --id start/answer
```

* `check` reads the page and checks its structure. `guide` copies the marked chapter to a new file. `extract` creates a new directory with an index, a folder per example, any adjacent files, the expected observation and a `case.txt` record with the mode, inputs and expected observation. Its second line distinguishes output, standard error and exit status even when the bytes in `expected.txt` are identical. It skips deliberate errors unless asked to include them. Evaluate the contents of `expression.txt` with `eval --type --expr`. Source files use `answer.ava`.
* Only `test` executes the examples. Use trusted local documents and an explicit compiler you trust. Each program runs with your permissions. Fresh working directories prevent accidental name collisions. They provide no isolation from the rest of the computer. Child processes inherit the environment. The greeting exercise sets one variable with `/usr/bin/env`.
* `--id` accepts a group or a complete ID. The default compiler is `./ava`. The default test directory is `.avadoc-work`. Give `-o` a fresh path for concurrent runs. The tool removes its known test files. Extra files written by a program or a partial extraction can remain for inspection. It never clears an existing directory.
* Use the [small page](../../examples/documentation/page.md) as a template. The supported subset uses LF or CRLF, column-one backtick fences, one directive per Ava block and explicit result labels. A longer outer fence protects a nested example. An ID consists of two lowercase ASCII components separated by a slash. Use letters, digits or hyphens. The planner checks ASCII heading destinations in the guide’s contents table.
* The modes are `check`, `run`, `eval`, `eval-type`, `test`, `reject`, `fixture` and `illustration`. Use `at=LINE:COLUMN` for the first diagnostic of a rejection. Add `phase=lexer` for the lexical form. Exact output includes the final newline inside a text fence. A test example expects one passing case and zero other outcomes.
* `arg` supplies one word. `stdin` is percent-encoded followed by LF. `file=input:` creates an empty file. `file=math.ava:@modules/math` copies a named fixture. Only the two companion fixture filenames and `env=GREETING:Hi` are supported. The input page is limited to 256 KiB. Each invocation has 30 seconds and 16 KiB combined output. Each capture uses a fresh arena.
* Test the tool with `sh examples/documentation/check.sh`. It mutates disposable copies and compares independent extractions. Neither a network connection nor a website build is needed.
