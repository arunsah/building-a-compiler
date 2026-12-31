# Where did this spelling first appear?

Build at the repository root and run `sh examples/names/check.sh`. For the two
input files preserve their UTF-8 bytes exactly. The decomposed accent on line
one of right.names is intentional.

```sh
./ava eval examples/names/pool.ava
./ava eval examples/names/positions.ava
work=$(mktemp -d)
./ava build examples/names/repeat.ava "$work/repeat"
# Linux x86-64
chmod +x "$work/repeat"
(cd examples/names && "$work/repeat")
```

```text
First repeat: café
  first  left.names:2 (5 bytes)
  again  right.names:1 (6 bytes)
Read 6 names and found 3 distinct identifiers
```

[repeat](repeat.ava) owns keys and discards each source after processing.
[lexer](lexer.ava) keeps spans into [immutable snapshots](sources.ava).
[tokens](tokens.ava) prints the shared lexical subset for input.ava.
[diagnostic](diagnostic.ava) shows two excerpts after registry growth.
[malformed](malformed.ava) renders an escaped excerpt even when decoding fails.
The scanner recognises a teaching subset and does not resolve bindings.

The script compiles [client](client.ava) against an interface generated from
[provider](provider.ava). It saves the caller, changes the provider's spelling
and default and compares the old client with a rebuilt one. It also exercises
a changed signature, missing and duplicate symbols and exact C linkage.
Use the script for setup. An ordinary source import of provider.ava would skip
the interface boundary being tested.
