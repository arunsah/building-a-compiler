# Who chooses the type?

Run these from the root with ./ava eval examples/traits/meter.ava or run sh examples/operators/check.sh. Each valid main returns 42.

* meter.ava gives one instrument two reading modes and a distinct cursor type for each mode. Compare borrowed.ava, which recovers T from an item of type &T.
* convert.ava, choices.ava and products.ava progress from one output to identically named outputs and finally two applications of one trait.
* constraints.ava asks for an item, an ability and an exact type in three different functions.
* defaults.ava and override.ava show the method selected by the implementation. Try removing the u8 override.
* errors/ contains small negative tests. A duplicate implementation cannot be repaired by changing just its output.

When migrating an old cursor, replace impl Iterator[T] for Cursor with impl Iterator for Cursor and define type Item = T inside it. Replace Iter[Cursor, T] with Iter[Cursor]. Use Iterator[Item = T] in a bound when another argument must agree with the cursor.

## An output must follow from the bound

Try `./ava check examples/traits/errors/qualified.ava`. The definition promises an `i32` output and tries to select `bool`. It fails even without a call. Change `Out = bool` to `Out = i32` and let `main` call `choose(42)`. The result is 42.
