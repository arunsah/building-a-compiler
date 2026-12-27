# Recovering from a short transfer

Run `sh examples/streams/check.sh` from the repository root. With a strict C17
build of ava, the pure examples run in the interpreter. Linux x86-64 also
executes the binaries. The test script creates all files in a fresh directory.

* [refusal](refusal.ava) sends separate 4, 2 and LF fragments. The device returns
  a move-only ticket on its first refusal, even if the renderer keeps trying.
* [quota](quota.ava) pauses immediately after C3 of C3 A9. Compare explicit,
  line and full flushing with `./ava test examples/streams/quota.ava`.
* [progress](progress.ava) queues six old bytes and offers three new bytes.
  Two are accepted. Only one needs to be offered again.
* [short](short.ava) overwrites its scratch array on every read. It exercises
  six splits of café, a short final scalar, an error after four bytes and the
  two outcomes of a zero-byte limit.
* [files](files.ava) uses a private working directory with a five-byte café.txt
  and an eight-byte binary. The harness checks the original copy after a second
  creation attempt. It also injects close results into an isolated module,
  checks for four close attempts, and verifies the compile-time and interpreter
  boundaries.

`flush()` remains the caller's responsibility. A successful enqueue only tells
you that the writer has accepted those bytes.
