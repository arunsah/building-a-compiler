# Whose bytes are these?

Build the compiler at the repository root and run `sh examples/host-files/check.sh`. The test supplies fresh file names, checks both output streams and the exit status, and runs the generated programs on Linux x86-64. Use a temporary working directory for your own file experiments. Interpreted programs have access to your files.

```sh
printf 'red blue red green blue' > words.txt
./ava run examples/host-files/words.ava -- words.txt
```

Use an unused input name. Expect `blue 2`, `red 2` and `green 1` on separate lines. The counter accepts at most 65,536 bytes of UTF-8. It splits at ASCII whitespace and compares spellings byte for byte. Status 1 indicates a bad argument, 2 a file error, 3 a text error, 4 insufficient reporting storage and 5 excess input.

[total.ava](total.ava) uses the allocator requested by `main`. Compare [the explicit 64-byte arena](../execution/provider.ava). The interpreter grows storage on demand. Request fixed capacity with `--arena 16MiB`. Its bytes are reclaimed together. Native Linux delegates to a page provider. An explicit override never retries with the application provider.

[tickets.c](tickets.c) checks the interpreter's file table directly. [The stream tests](../streams/check.sh) inject a close error. [The filesystem tests](../filesystem/check.sh) cover scans, metadata, failed installation and publication.
