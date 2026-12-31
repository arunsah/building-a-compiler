# Generic structures, enums and pattern matching · Lesson 29

Run these commands from the repository root after building the compiler. The interpreter prints the full result of `main`. A Linux exit status keeps only the low byte.

```sh
./ava show calls examples/generic-data/entries.ava --no-prelude
./ava show layout examples/generic-data/layout/entries.ava --no-prelude
./ava show typed examples/generic-data/inference/widths.ava
./ava eval examples/generic-data/defaults/exercise.ava
```

## Which values share a type?

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Two competitions](entries.ava) | 34 | Exchange the span arguments to get 22. Both spans score 42. |
| [Projections](cursor-fields.ava) and [destructuring](cursor.ava) | 42 each | Read 20 and 22 from successive counters. Pass the original cursor twice to get 40. |
| [Nested pattern](pattern-widths.ava) | 42 | The leading unit takes no cells. The position of `n` depends on the width of `T`. |
| [Two paths to one declaration](imports/main.ava) | 42 | `Card[T = u8]` and `cards.Entry[u8]` share a type. The score comes from [the defining module](imports/cards.ava). |

## How much space do the fields need?

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Nested cells and entries](layout/entries.ava) | 42 | Use `show layout` to find the three fields of `Examples` at offsets 0, 4 and 12. Exchange the arguments of `Pair[u8, Task]` to see the cycle through `Pair.item`. |
| [Generic offset query](layout/offsets.ava) | 48 | The same field path gives 4 for a byte entry and 8 for a span entry. |
| [A callback returning a larger step](layout/deferred.ava) | 16 | `Step[u64]` stores a value and a code address. The first call needs a 24-byte result. Inspect both layouts without expanding every possible successor. |

## What determines the type?

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Integer widths](inference/widths.ava) | 271 | The addition gives 4 in `u8` and 260 in `u16`. A typed local supplies the third entry's type through shorthand. |
| [Blocks and literals](inference/scope.ava) | 49 | A block changes `item`. The expected type identifies the owner of `.{ item }`. |
| [A partially known argument](inference/hint.ava) | 42 | The parameter identifies `Entry`. The field determines the type argument to `read`. |
| [Nested input](inference/nested.ava) | 260 | The second field determines the width of an addition in the first. |
| [A callback written first](inference/callback.ava) | 42 | Look for `Convert[u16, bool]` in `show typed`. The comparison determines the output. |
| [Partial and named type arguments](inference/arguments.ava) | 42 | Supply either the input or the output explicitly. Compare the two inferred types. |
| [Evaluation order](inference/effects.ava) | 62 | `right` saves 2 before `left` saves 6. The IR arranges the saved values in field order. |

## When is a default calculated?

```sh
./ava show eval-ir examples/generic-data/defaults/rounds.ava
./ava show ir examples/generic-data/defaults/rounds.ava
```

The evaluation IR contains two calculations of `Round.entry_bytes`. Look for the constants 12 and 8 in the runtime IR.

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Two rounds](defaults/rounds.ava) | 128 | Exchange the round declarations. Each application keeps its own size. |
| [A bound supplies zero](defaults/zero.ava) | 42 | Compare the default type, an expected type and a supplied value. |
| [Explicit value inside a default](defaults/finite.ava) | 6 | Change the inner literal to `Marker[T] {}` to make the calculation depend on itself. |
| [The width exercise](defaults/exercise.ava) | 272 | Change `let b: Entry[u16] = .{` to `let b = Entry {` to get 16. Both entries still occupy eight bytes. |

## Which type arguments belong to a method?

```sh
./ava show calls examples/generic-data/members/members.ava
./ava show typed examples/generic-data/members/members.ava
./ava show eval-ir examples/generic-data/members/saved.ava
./ava show ir examples/generic-data/members/saved.ava
```

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Free function](members/free.ava) | 42 | Follow `project[T, U]` from an entry of spans to an entry of lengths. |
| [Generic implementation](members/members.ava) | 42 | Both calls select `Entry[Span].map[u32]`. Look for item sizes 8 and 1 and compare the original score with the awarded copy. |
| [Saved method](members/saved.ava) | 42 | Change both remaining `let` bindings to `const`. Only `main` remains in the runtime IR. |
| [Two concrete owners](members/disjoint.ava) | 42 | Compare `offset` for byte and 16-bit entries. Try adding the same name to the uniform implementation. |
| [Method exercise](members/exercise.ava) | 82 | Replace `s.end > 40` with `s.end`. The two specialisations of `map` become one. |

## When does an entry need equality?

```sh
./ava show ir examples/generic-data/conditional/equality.ava
./ava show calls examples/generic-data/conditional/nested.ava
./ava eval examples/generic-data/conditional/callback.ava
./ava eval examples/generic-data/conditional/checkpoint.ava
```

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Equal scores](conditional/equality.ava) | 42 | Follow the false branch after `Span.equal`. Neither score is read on that path. |
| [Nested entries](conditional/nested.ava) | 42 | Follow `same` through two entry comparisons to `Span.equal`. |
| [A function wins](conditional/callback.ava) | 42 | Raise the first score to 43. The winning callback now returns 22. |
| [Derived comparison](conditional/derived.ava) | 42 | The two tuple items have different endpoints. Try giving both cards the same item. |
| [An unused type argument](conditional/unused.ava) | 42 | The label stores only an integer. Its function type argument needs no comparison. |
| [Conditional weight](conditional/custom.ava) | 42 | Trace the default extra weight of 2 from the trait to the item. |
| [Field bounds](conditional/heads.ava) | 42 | Change the unused field to `Holder[Packet[u32]]`. The checker still needs evidence that the packet has a weight. |
| [Imported alias](conditional/alias.ava) | 42 | The client owns `Points`. One implementation covers both spellings of the library's entry type. |
| [Equality exercise](conditional/exercise.ava) | 4 | Comparing only the scores gives 5. Comparing only the items gives 6. |
| [Two rounds](conditional/checkpoint.ava) | 42 | Exchange the byte entries. Then change the tie result to `(false, b)`. The deliberately readable dummy winner changes the result to 4. |

## Enums and pattern matching

Start with [the competition](contest/main.ava) and [its rules](contest/rules.ava). The first round ends in a tie. The second produces a winner with 42 points. The examples below isolate each step.

```sh
./ava eval examples/generic-data/contest/main.ava
./ava show layout examples/generic-data/alternatives/layout.ava
./ava show eval-ir examples/generic-data/calculations/masks.ava
./ava show ir examples/generic-data/evidence/exercise.ava
./ava show asm examples/generic-data/transport/split.ava
```

### How do variants carry a code or a policy?

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Plain alternatives](verdicts/plain.ava) | 42 | Compare two values of the same enum. Remove the derive request to see which expression needs it. |
| [Explicit codes](verdicts/numeric.ava) | 404 | The HTTP code is 404. The Linux exit status is 148. |
| [Replay policy](verdicts/verdict.ava) | 3 | The same property works on a constant and a reassigned variable. |
| [HTTP metadata](verdicts/http.ava) | 129 | `Busy` supplies its own delay and retry flag. `NotFound` uses both defaults. |
| [A shared policy](verdicts/metadata.ava) | 42 | `Win` and `Bonus` have the same policy but different identities. |
| [A duplicate tag](verdicts/exercise.ava) | 36 | Replace 3 with `258u16 as u8`. The conversion produces the code already assigned to `BelowCut`. |

### What does each variant store?

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Generic decisions](alternatives/decision.ava) | 12 | Compare inference from the winner with the explicit types used for a tie. |
| [Payload forms](alternatives/events.ava) | 5 | Compare two fields with one tuple field. The named initialisers run in source order and the unit expression increments n. |
| [A record for comparison](alternatives/order-control.ava) | 425 | Trace the same updates with an ordinary record and a unit argument. |
| [Two alignments](alternatives/layout.ava) | 16 | Inspect the offsets of `Tick` and `Pixel` with `show layout`. Their first payload fields start at bytes 8 and 4. |
| [Four messages](alternatives/exercise.ava) | 16 | Replace every `u64` with `u8`. The size falls to 12. |

### Which arm runs?

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Conditions in order](matches/conditions.ava) | 42 | The tens digit counts tests. The units digit identifies the selected arm. |
| [A guarded Boolean](matches/threshold.ava) | 123 | Compare the default threshold with 43. The unguarded `true` arm handles the lower score. |
| [Saving the subject](matches/guard.ava) | 112 | A failed guard changes the variable. The next arm still sees the original state. |
| [Result types](matches/results.ava) | 11 | The returning branch contributes no value to the join. The other branch wraps in `u8`. |
| [Binding named fields](matches/events.ava) | 42 | Change the order of the `Click` fields. Follow x and y by name. |
| [A guard with a write](matches/exercise.ava) | 26 | The three traces are 12, 11 and 3. Reloading the subject would turn 12 into 13. |

### When is a pattern calculated?

| Programme | Result | Experiment |
| --- | ---: | --- |
| [One constant operand](calculations/score.ava) | 42 | Look for 36 in runtime IR. The addition still uses the input. |
| [Expected widths](calculations/width.ava) | 264 | The same addition produces 260 in `u16` and 4 in `u8`. |
| [Local constants](calculations/local.ava) | 42 | Build a mask from two destructured constant bindings and use it as one label. |
| [Alternatives or bitwise OR](calculations/masks.ava) | 42 | `READ \| WRITE` matches either constant. Wrapping the expression in a const block matches the combined value. |
| [A generic label](calculations/layout.ava) | 42 | Each concrete type supplies its own size when the label is calculated. |
| [A loop in a constant](calculations/loop.ava) | 42 | The inner calculation sees the current iteration's n. |
| [A skipped expression](calculations/branches.ava) | 42 | Change `false` to `true` to reach the zero divisor during compilation. |
| [Wrapping labels](calculations/exercise.ava) | 60 | Insert an arm for 4 after the addition. The compiler reports an unreachable pattern. |

### Which integers remain uncovered?

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Two halves](intervals/bytes.ava) | 42 | The first range excludes 128. The second includes 255. Move the second start to 129 to expose a gap. |
| [First matching arm](intervals/overlap.ava) | 42 | The singleton 42 takes priority. Move it below the overlapping range to make it unreachable. |
| [A shared guard](intervals/guard.ava) | 39 | 49 belongs to both alternatives. Their shared guard executes once. |
| [Computed endpoints](intervals/computed.ava) | 42 | The boundary is 1 for `u8` and 4 for u32. |
| [Integer extremes](intervals/limits.ava) | 42 | Check coverage at both ends of the signed and unsigned 64-bit domains. |
| [A guarded range](intervals/exercise.ava) | 100 | Only 0, 1 and 2 reach the third arm. Starting the last range at 4 leaves 3 uncovered. |

### What makes a payload read valid?

| Programme | Result | Experiment |
| --- | ---: | --- |
| [The last arm](evidence/winner.ava) | 42 | Inspect the successful test before reading the final winner. |
| [A unit field](evidence/unit.ava) | 42 | The field has a logical position and no numbered IR result. |
| [Two pair arms](evidence/work.ava) | 42 | When the first guard fails, the second arm tests the variant again. |
| [Changing a local](evidence/saved.ava) | 42 | A guard replaces the local with `Idle`. Both arms examine the saved pair. |
| [Two subjects](evidence/exercise.ava) | 42 | Each winner needs its own successful test before the two values can be added. |

### How do payloads survive calls and copies?

Run [the client](active/client.ava) to load [the Box declaration and constructor](active/pack.ava).

| Programme | Result | Experiment |
| --- | ---: | --- |
| [A constant choice](active/choice.ava) | 42 | Change `choose(false)` to `choose(true)` and look for `twice` in the runtime IR. |
| [Saved constructors](active/constructor.ava) | 42 | Compare an explicit type argument, an expected type and a constant function value. |
| [A constructor in a generic function](active/generic.ava) | 42 | The expected function type fixes the concrete `Box`. |
| [An anonymous adapter](active/adapter.ava) | 42 | Supply x and y in reverse order. The button field keeps its default. |
| [An imported constructor](active/client.ava) | 42 | Compare a constructor reference with a function returned by the imported module. |
| [A contextual default](active/nested.ava) | 42 | The saved winner survives the reassignment to the default tie. |
| [Reusing storage](active/reuse.ava) | 126 | Three iterations return a pair, a callback and an empty value. The saved pair still contributes 42. |
| [A function as payload](active/exercise.ava) | 42 | Replace `const first` with `let first` and inspect when the indirect call executes. |

### Which values support equality?

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Handwritten equality](comparisons/keys.ava) | 42 | Two revisions of the same key compare equal. Only two comparisons invoke `Key.equal`. |
| [Winning with a callback](comparisons/callback.ava) | 42 | Match the tie, then try comparing it with itself. The function type has no equality implementation. |
| [A shared replay flag](comparisons/metadata.ava) | 42 | Two `false` flags belong to distinct variants. |
| [Operand evaluation](comparisons/order.ava) | 12 | Both operands run once, left to right, even when the tags differ. |
| [Short circuit](comparisons/short.ava) | 42 | Change the second pair's leading 2 to 1 to expose the zero divisor in `Probe.equal`. |
| [Matching by variant](comparisons/selection.ava) | 42 | An always-`true` equality method cannot make `Blue` match `Red`. |
| [Two kinds of pick](comparisons/exercise.ava) | 15 | Change b to `Pick.Second(y)`. The first two tests turn `false` and the result becomes 12. |

### How many words cross the call?

The register names refer to the private Ava calling convention for x86-64 Linux. Compare the memory sizes in `show layout` with the eight-byte component slots in the assembly.

| Programme | Result | Experiment |
| --- | ---: | --- |
| [A mutable input](transport/copy.ava) | 42 | The caller keeps three distinct first components, 18, 19 and 20. |
| [An effect without a word](transport/unit.ava) | 42 | The unit expression increments the counter before the call. |
| [The last argument register](transport/split.ava) | 42 | Inspect the direct and indirect calls. The tag goes in `r9` and the next word goes on the stack. |
| [A nested destination](transport/relay.ava) | 42 | Find the saved `r10` across the indirect call. A later tie leaves the earlier pair intact. |
| [An early error](transport/early.ava) | 49 | The inner function returns two words. The enclosing error result needs a third, zeroed word. |
| [A split input and a wide result](transport/exercise.ava) | 42 | Replace `.Some(27)` with `.None`. The same three result slots now hold the tie and two zeros. |

### Can we put the rules in a separate source file?

| Programme | Result | Experiment |
| --- | ---: | --- |
| [The complete competition](contest/main.ava) | 42 | Exchange the two byte entries. The winner stays the same. Lower the second minimum from 43 to 42 to get 5. |

## Compiling the library separately

Run each block from the repository root with `./ava` built from this checkout. Keep `lib` beside the compiler. Each block creates a new directory because Ava refuses to overwrite output files. The provider writes an object and an interface with the same base name. Copying the caller into that directory makes its relative import read the generated interface.

### Can the client invent a type?

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Pixels](interfaces/client.ava) | 42 | The [provider](interfaces/types.ava) has never seen a pixel. Remove the derive request from Pixel and inspect the comparison diagnostic. |
| [Two applications](interfaces/exercise.ava) | 42 | Compare decisions containing a key and a byte. Inspect the two equality implementations in `show ir`. |
| [Aliases](interfaces/use-bundle.ava) | 42 | The [bundle](interfaces/bundle.ava) re-exports [two declarations](interfaces/family.ava). Duo supplies one type argument. Maybe and Choice refer to one enum. |
| [Concrete wrapper](interfaces/use-wrapper.ava) | 42 | The [library](interfaces/wrapper.ava) keeps its generic helper private. Only score needs a public symbol. |
| [Receipts](interfaces/use-review.ava) | 42 | Inspect the [provider](interfaces/review.ava). Finding is public, Stamp describes a private field, and Scratch disappears from the interface. |
| [Callback result](interfaces/use-callback.ava) | 42 | The [library](interfaces/callback.ava) never constructs a box. Its link name still describes the result of the callback. |
| [Boxed keys](interfaces/use-boxed.ava) | 42 | The [source library](interfaces/boxed.ava) ignores the revision when comparing keys. Try publishing it below. |

```sh
src=examples/generic-data/interfaces
out=$(mktemp -d)
./ava emit obj "$src/types.ava" "$out/types.o" --as-library --module acme.types
cat "$out/types.ava"
cp "$src/client.ava" "$out/"
./ava eval "$out/client.ava"
./ava emit obj "$out/client.ava" "$out/client.o"
./ava link "$out/client.o" "$out/pixels"
```

The interpreter prints 42. The client can generate all the comparisons locally, so the link command needs only its own object. Try [the callback graph](interfaces/graph.ava) as a library root with `--module acme.graph`. Follow the reference from Ticket back to itself and find Stamp in the callback's context.

### What can the interface reproduce?

Compile the callback provider before the client. Only the generated declaration and the object go into the client directory.

```sh
src=examples/generic-data/interfaces
out=$(mktemp -d)
./ava emit obj "$src/callback.ava" "$out/callback.o" --as-library --module acme.callback
cp "$src/use-callback.ava" "$out/"
./ava emit obj "$out/use-callback.ava" "$out/client.o"
./ava link "$out/client.o" "$out/callback.o" "$out/app"
```

The executable returns 42 on x86-64 Linux. Now try a comparison with a dependency two fields deep.

```sh
./ava eval "$src/use-boxed.ava"
./ava emit obj "$src/boxed.ava" "$out/boxed.o" --as-library --module acme.boxed
```

The interpreter prints 42. The last command deliberately fails with `cannot regenerate handwritten equality for 'Key'`. Neither output is created. Try replacing the handwritten implementation with `@derive(Equal)` on `Key`. Publication now succeeds, but comparing different revisions gives false and the source program returns 0.

### Who calculates the field default?

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Pixels and headers](formulas/client.ava) | 42 | The [plan](formulas/plan.ava) resolves the aliases for two layout queries. The caller's own size_of returns 99. |
| [Grouped denominator](formulas/exercise.ava) | 82 | In [Tile](formulas/tile.ava), remove the parentheses around the sum to get 118. |

```sh
src=examples/generic-data/formulas
out=$(mktemp -d)
./ava emit obj "$src/plan.ava" "$out/plan.o" --as-library --module acme.plan
cat "$out/plan.ava"
cp "$src/client.ava" "$out/"
./ava show eval-ir "$out/client.ava"
./ava show ir "$out/client.ava"
./ava eval "$out/client.ava"
```

Find `32usize` in the interface. The client supplies the missing sizes, 3 and 8. Look for the two divisions in evaluation IR and the saved counts, 10 and 4, in runtime IR. As a separate error experiment, add `let empty = Plan[()] { item = (), count = 7 }` inside main. Unit has size zero. Even an explicit override requires a valid default for that application.

### Which changes invalidate an old caller?

| Programme | Result | Experiment |
| --- | ---: | --- |
| [HTTP status](compatibility/client.ava) | 42 | Change the [provider's](compatibility/http.ava) tag from 503 to 502. Compare that with changing only the retry flag. |
| [Generic event](compatibility/use-event.ava) | 42 | Change `x: T` to `x: u32` in [Event](compatibility/event.ava). The old object's link diagnostic identifies Event.Move.x. |
| [Pricing a job](compatibility/exercise.ava) | 42 | In [Job](compatibility/job.ava), try changing the default rate, changing the calculation, or inserting a variant before Work. |

```sh
src=examples/generic-data/compatibility
old=$(mktemp -d)
new=$(mktemp -d)
./ava emit obj "$src/http.ava" "$old/http.o" --as-library --module acme.http
cp "$src/client.ava" "$old/"
./ava emit obj "$old/client.ava" "$old/client.o"
./ava show link-names "$old/client.ava"
./ava link "$old/client.o" "$old/http.o" "$old/original"
sed 's/retry = true/retry = false/' "$src/http.ava" > "$new/provider.ava"
./ava emit obj "$new/provider.ava" "$new/http.o" --as-library --module acme.http
./ava link "$old/client.o" "$new/http.o" "$new/relinked"
cp "$src/client.ava" "$new/"
./ava emit obj "$new/client.ava" "$new/client.o"
./ava link "$new/client.o" "$new/http.o" "$new/rebuilt"
```

On x86-64 Linux the exit statuses are 42, 2 and 42. The original client has its own copy of the retry policy. Repeat with fresh directories and `sed 's/503/502/'` instead. The old client now fails to link. Look for `HttpStatus.Busy` in the diagnostic.

### One competition, two builds

| Programme | Result | Experiment |
| --- | ---: | --- |
| [Tickets](contest/no-equality.ava) | 42 | Compare scores and match a winner. Adding `if result != result { return 1 }` before the final match requires Equal on Ticket. |
| [Inferred winner](contest/use-limited.ava) | 42 | The [limited root](contest/limited.ava) publishes only classify. Its parameter tells the checker which Winner to construct. |
| [Two interfaces](contest/both.ava) | 42 | Import the types from the full interface and the operation from the limited one. Reverse the imports. Supply just one implementation at link time. |

Use [the same client](contest/main.ava) with the [source rules](contest/rules.ava) and with the generated interface.

```sh
src=examples/generic-data/contest
out=$(mktemp -d)
./ava eval "$src/main.ava"
./ava build "$src/main.ava" "$out/whole"
./ava emit obj "$src/rules.ava" "$out/rules.o" --as-library --module acme.rules
cp "$src/main.ava" "$out/"
./ava check "$out/main.ava"
./ava show ir "$out/main.ava"
./ava emit obj "$out/main.ava" "$out/client.o"
./ava link "$out/client.o" "$out/rules.o" "$out/contest"
./ava emit obj "$src/limited.ava" "$out/limited.o" --as-library --module acme.rules
cp "$src/both.ava" "$out/"
./ava emit obj "$out/both.ava" "$out/both.o"
./ava link "$out/both.o" "$out/limited.o" "$out/both"
```

The source interpreter prints 42. Interpreting `"$out/main.ava"` instead stops at the first external call. Inspect `client.o` with `objdump -r` on Linux. Three relocations name the same classifier. The caller supplies 40, 40 and 43. Both library roots publish the same operation under `acme.rules`, so linking both provider objects together would duplicate its definition.

Run the executables on x86-64 Linux. Each should return 42.

```sh
for app in "$out/whole" "$out/contest" "$out/both"; do
    chmod +x "$app"
    if "$app"; then result=0; else result=$?; fi
    printf '%s returned %s\n' "$app" "$result"
done
```
