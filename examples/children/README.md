# Running a child

Use `./ava run examples/children/echo.ava` to send a two-word argument to `/usr/bin/printf`. Run `sh examples/children/check.sh` from the repository root for the complete controls. The script builds a small C child, checks the interpreter and emits x86-64 Linux executables. On that target it runs both routes.

[lab.ava](lab.ava) keeps a launch failure separate from exit 127, tests environment and directory inheritance, closes input, exercises back pressure in both directions and checks the shared output allowance. [one.ava](one.ava) expects a specific compiler diagnostic. An unrelated error at the same location must fail the example.

Supply an explicit executable path and arguments. No shell is involved. Use trusted executables. A timeout stops and collects the direct child. It cannot undo effects or supervise an independent descendant.
