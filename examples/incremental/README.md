# Reuse one finished action

Build ava as usual. From this directory's repository root run
`sh examples/incremental/check.sh` with Python 3.9 or later. For a small
experiment, use an empty scratch directory and repeat the last command.

```sh
t=$(mktemp -d)
./ava show dependencies examples/modules/diamond/main.ava --no-prelude
python3 -B tools/reuse.py "$t/record" "$t/program" build examples/modules/diamond/main.ava --no-prelude
```

The first build misses. A subsequent hit still performs dependency
discovery and reads the input bytes. Try editing a copy of the diamond.
The model folder has a second small helper for experimenting with changes.
The test compares raw output with a fresh action on every successful run.

Use a separate record and output per action. Both paths are replaceable.
Keep them outside the input tree, except for generated interfaces passed
to a later action. Pass either one Ava source for build, obj or interface,
or ordered objects for link, followed by the compiler options. The script
uses ./ava or AVA pointing directly to the compiler. Make generated files
executable with chmod +x on Linux before running them.

This local teaching cache assumes a trusted private workspace, one writer,
stable inputs during an action and the matching compiler and library.
It stores one successful result per record and checks its contents on
every hit. It does not authenticate artifacts, replay warnings, preserve
output permissions or coordinate a transaction across several actions.
A failure leaves earlier outputs in place. Stop the build on failure.

The version 2 dependency report records the resolved core and std roots,
the paths of the selected standard providers and the module IDs that
supply standard package identities. A dash means a missing path. The
tests switch a library link between requests and compare both the fresh
and reused diagnostics. They also evict a record while leaving the output
in place. The next build must recreate the record.
