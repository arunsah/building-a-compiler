# Ask a question

Run `./ava check --type '250u8.wide_add(10)'` to see `u16`. With `eval --type` the answer is `u16 = 260`. Compare `./ava eval --type examples/evaluation/report.ava` with `./ava run examples/evaluation/report.ava`. The latter exits with 42 and leaves the message without a newline.

Run `sh examples/evaluation/check.sh` to check types, output, failed diagnostics and source positions.
