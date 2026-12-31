# avaprof

Read a [version 1 interpreter profile](../../examples/profiles/README.md#reading-version-1) with an Ava program. No Python or network connection is involved. Start in the repository root with a [built compiler](../../README.md#run-a-program).

## Try a small file on macOS or Linux

```sh
d=$(mktemp -d)
./ava eval examples/sum-even.ava --profile "$d/even"
data=$(cat "$d/even"; printf .)
./ava eval tools/avaprof/count.ava -- "${data%.}"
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
./ava eval "$d/edit.ava" --profile "$d/long"
"$d/avaprof" summary "$d/even"
"$d/avaprof" compare "$d/even" "$d/long"
```

Expect 42 in both runs and 265 → 283 dispatches. [profile.ava](profile.ava) checks the structure, targets, flow, reachability and totals before [text.ava](text.ava) prints a summary or a comparison. Compare requires matching layouts and prints changed rows. Identical layouts can still describe different instructions. Retain the source and compiler used for each run.

File inputs must be UTF-8 and at most 8 MiB each. A successful command exits with 0. Expect 2 for command usage and 1 for a rejected profile, a layout mismatch or an input error. The program under observation has its own result. Run `sh tools/avaprof/check.sh` for local tests and Linux executable checks when available.

## Make an offline report on x86-64 Linux

```sh
"$d/avaprof" report "$d/even" --output "$d/even.html"
sh examples/profiles/measure.sh "$d/runs"
p="$d/runs/pairs-last"
"$d/avaprof" series 0 20 8 "$p-8.avp" 16 "$p-16.avp" \
    32 "$p-32.avp" 64 "$p-64.avp" --output "$d/growth.html"
"$d/avaprof" arena --output "$d/arena.html"
"$d/avaprof" image > "$d/token.bin"
od -An -v -tx1 "$d/token.bin"
```

Open each HTML file locally. `report` gives dispatch shares and links between blocks. `series` takes a function ID, block PC and at least two size/file pairs. It plots measured visits in the supplied order. You supply the sizes and choose equivalent inputs. Change `pairs-last` to `pairs-first` and use a new output name to see four counts of one.

`arena` runs a separate [two-owner example](arena.ava). It uses three event slots and four snapshots. `image` runs that same example and writes a 24-byte encoding of the saved values to stdout. The shell can overwrite an existing file with `>`. The HTML commands themselves refuse an existing output path.

Run `sh tools/avaprof/check-pages.sh` to test the [renderer](report.ava), including the binary image on Linux. The generated pages contain the names and counts from the selected inputs. Review them before sharing.
