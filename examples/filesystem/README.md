# From a path to a complete report

Run `sh examples/filesystem/check.sh` from the repository root. The script creates its own tree. The interpreter runs the workspace tests on macOS and Linux. Linux x86-64 also runs the generated executables in a second directory.

* [Components](components.ava) counts names separately from special components. [Paths](paths.ava) keeps invalid UTF-8 and normalises a relative spelling explicitly.
* [Lookup](lookup.ava) compares two spellings of the same file. [Held](held.ava) renames a directory and reads through the original handle.
* [Entries](entries.ava) gives two cursors separate positions. [Rejected examples](errors) keep a stale loan or reuse a consumed writer.
* [Direct changes](changes.ava) compares truncation and append through hard links and bounds a lazy directory copy.
* [Publish](publish.ava) tries a competing create and an executable replacement. The script injects two errors into a disposable library copy using [this fixture](faults.ava.inc).
* [Inventory](inventory.ava) accepts a source and report directory. It publishes sorted UTF-8 .ava names, one per line, and prints regular source and directory counts. This small example uses 32 KiB of arena space and requires the first source to fit in 1024 bytes. A 1025th byte makes it exit with 11 and keep the previous report.

Use a directory under your control for staged output. Temporary names use exclusive creation. A directory handle keeps the parent open through rename. It cannot keep another writer with directory access from changing entries. The Linux target requires renameat2 for no-replace installation and procfs for resolved names.
