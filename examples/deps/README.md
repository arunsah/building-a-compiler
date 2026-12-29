# Which files belong to one run?

From the companion root, run `sh examples/deps/check.sh`. It runs two
interpreter tests and builds the application. Linux x86-64 with procfs
also runs the native checks. To explore it on that target, choose a fresh
output path and run

```sh
./ava build examples/deps/main.ava deps
chmod +x deps
./deps examples/deps/diamond/root.list
./deps examples/deps/diamond/root.list --graph
./deps examples/deps/diamond/root.list --why shared.list
./deps examples/deps/diamond/root.list --dependents shared.list -o report
```

The diamond has four sources and five uses. Three lines refer to shared.
The shortest path goes through left. Swap the two root lines to select
right. Put `./left.list` in shared in a scratch copy to see the cycle.

Each nonempty UTF-8 line names one dependency relative to the resolved
parent directory. LF and CRLF are accepted, and the last line may end at
EOF. Spaces and # are literal. A leaf can be empty. Use ordinary stable
files with UTF-8 paths free of NUL, CR and LF. This exercise takes explicit
lists. Ava programs need no list file. Query paths are relative to the
resolved root's directory. Output paths are relative to the invocation.

Only use a separate report destination. The application rejects existing
aliases of a source under the stable-input assumption. It stages one
replacement after successful traversal and rendering. Standard output can
still be partial on a failed write. The tool returns 0 on success or 1 on
failure. Reports contain absolute paths for local inspection.

The application caps files at 4,096, individual source bytes at 1 MiB,
combined source bytes at 16 MiB and uses at 262,144. Paths, allocation
rounding, graph storage and buffered output require additional memory.
