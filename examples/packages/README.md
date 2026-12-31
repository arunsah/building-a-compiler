# A chart in one source file

From the companion root, with ./ava built and Python 3.9 or later, run
`sh examples/packages/check.sh`. Or try the following with a new store.

```sh
t=$(mktemp -d)
cp examples/packages/chart.ava "$t/chart.ava"
python3 -B tools/packages.py fetch "$t/chart.ava" examples/packages/mirror "$t/edition"
python3 -B tools/packages.py verify "$t/edition"
python3 -B tools/packages.py offline "$t/edition" eval "$t/chart.ava"
python3 -B tools/packages.py offline "$t/edition" build "$t/chart.ava" "$t/chart" --reproducible
```

Expect 42. Copy chart.ava, the edition directory and the matching
compiler and lib to replay elsewhere. The local mirror simulates the
publisher. No registry, network, project file or version solver is needed.
The release numbers and names in this exercise are fixtures.

* An exact domain/name@major.minor.patch selects a package directory.
  The domain has dotted lowercase ASCII labels. Name is an Ava identifier.
  Use an alias for a keyword. A submodule follows another slash. Pick
  one release per domain and name throughout discovery.
* Fetch copies the selected source graph into a new directory beside a
  receipt. Verification compares the whole tree with that receipt.
  Record the printed receipt fingerprint separately for an edition.
  Use stable trusted trees without links and one writer. Keep the mirror,
  store and client separate. Use only local files within a package, exact
  imports for other packages, and the bundled standard library.
* Direct `./ava eval examples/packages/chart.ava --packages examples/packages/mirror`
  selects a working tree without receipt checks. The offline driver adds
  verification. Both modes only read local inputs. The receipt covers
  the selected package files. Ship the client and toolchain separately.
* `--reproducible` uses module/ID/filename for native fault and call
  locations. Use `show dependencies` to map IDs back to files. Keep the
  same source names, graph, options, toolchain and target. This flag
  does not change user data such as strings containing an absolute path.

An exact release root must be a directory. A submodule can name an Ava
file. A relative import can use .. within its own release, but crossing
into another release requires its full, exact package name. Verification
of a receipt checks saved bytes. The compiler checks package selection
during discovery. The offline wrapper supplies the store, and forwards
all application arguments after --, even a literal --packages.
