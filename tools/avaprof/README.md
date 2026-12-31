# avaprof

Read a [version 1 interpreter profile](../../examples/profiles/README.md#reading-version-1) with an Ava program. No Python or network connection is involved. Start in the repository root with a [built compiler](../../README.md#run-a-program).

## Try a small file on macOS or Linux

```sh
d=$(mktemp -d)
./ava run examples/sum-even.ava --profile "$d/even"
data=$(cat "$d/even"; printf .)
./ava run tools/avaprof/count.ava -- "${data%.}"
./ava test tools/avaprof/checks.ava
```

The result is 265 interpreter dispatches. The final dot protects the line feed from the shell. Remove just that dot when passing the argument. [count.ava](count.ava) reads one small argument in a 128 KiB arena. It returns −1 on invalid input, insufficient space or a total outside the positive i32 range. Use the native reader for larger files.

## Build the file reader

```sh
./ava build tools/avaprof/main.ava "$d/avaprof"
chmod +x "$d/avaprof"
```

Both hosts can build the executable. Run the following commands on x86-64 Linux. If you move the binary, copy the profiles too and adjust `d`.

```sh
sed 's/<= 12/<= 13/' examples/sum-even.ava > "$d/edit.ava"
./ava run "$d/edit.ava" --profile "$d/long"
"$d/avaprof" summary "$d/even"
"$d/avaprof" compare "$d/even" "$d/long"
```

Expect 42 in both runs and 265 → 283 dispatches. [profile.ava](profile.ava) checks the structure, targets, flow, reachability and totals before [text.ava](text.ava) prints a summary or a comparison. Compare requires matching layouts and prints changed rows. Identical layouts can still describe different instructions. Retain the source and compiler used for each run.

File inputs must be UTF-8 and at most 8 MiB each. A successful command exits with 0. Expect 2 for command usage and 1 for a rejected profile, a layout mismatch or an input error. The program under observation has its own result. Run `sh tools/avaprof/check.sh` for local tests and Linux executable checks when available.
