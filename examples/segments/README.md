# Working with a segmented arena

Run from the companion root. Start with a small fixed backing store so you can account for every byte.

```sh
./ava run examples/segments/basic.ava
```

[The program](basic.ava) requests two blocks of eight bytes. The first fills the first segment. A second segment adds sixteen bytes of payload without moving the first block. The output `24 16 2` gives total payload capacity, bytes reserved in it and segment count. On this target each segment also has a 40-byte private header. The two requests together need 104 bytes from the parent, plus any alignment gaps there.

```ava
var work = SegmentedArena.new(initial = 8, limit = 1024)
    with (allocator = parent)
```

Select the provider once. The arena obtains its first segment on demand. The initial value is a payload target in bytes. The limit covers its backing grants, including headers and any padding before the payload. The provider can still refuse. Zero initial requests the exact minimum for each new segment. Zero limit accepts empty grants only.

## Which operation do I need?

- Use `work.scratch()` in a nested scope when earlier data must survive. Until the child leaves, grow through the child. The parent can reuse all temporary space on success or error. A scratch scope does not undo writes to existing data.
- Use `work.reset()` after all dependent allocations have ended. It retains segments for reuse. Import `Resettable`.
- Use `work.trim()?` on an idle root to release the backing grants. A scratch borrower cannot trim the chain. Each upstream provider decides whether released space is reusable.
- Use `work.stats()` with `Inspect` for totals. Read `work.segment(i)` for a copy of one segment’s backing size, payload capacity and used bytes. `work.largest_fit(8)?` gives the largest payload the current and later segments can still accept at alignment eight without growing.

## Try the controls

```sh
./ava eval examples/segments/reuse.ava
./ava eval examples/segments/parser.ava
./ava run examples/segments/epochs.ava
sh examples/segments/check.sh
```

[Reuse](reuse.ava) returns 42 after a failed nested scratch allocation and several retries. Its tests show why 23 spare bytes need not fit a contiguous 20-byte request. [The parser](parser.ava) also returns 42. Remove the line that restores the cursor after the first parse and observe what changes.

[The training loop](epochs.ava) learns a constant prediction from two observations. It shares an upstream provider between independent workspaces. One allocation holds the parameter, one holds a batch and a third supplies temporary predictions and residuals. Counts refer to upstream grants.

```text
iteration 1 weight 10.5 grants 3
iteration 1000 weight 21.0 grants 3
```

[The script](check.sh) checks ordinary programs, expected rejections, and simulated release failures in a disposable library copy. On Linux x86-64 it also runs the generated executables, including [a page-backed example](pages.ava).
