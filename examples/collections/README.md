# Collections · Lesson 38

Choose a collection by the question you need to answer. Import each one from [`std/collections`](../../lib/std/collections/collections.ava). Each implementation has its own file.

| Collection | First example | Another use |
| --- | --- | --- |
| [`ArrayList[T]`](../../lib/std/collections/internal/array_list.ava) | [Correct three readings in order](array-list.ava) | [Undo and redo with two stacks](array-list-history.ava) |
| [`HashMap[K, V]`](../../lib/std/collections/internal/hash_map.ava) | [Distinguish zero stock from an unknown product](hash-map.ava) | [Count arrivals and break ties](hash-map-counts.ava) |
| [`HashSet[T]`](../../lib/std/collections/internal/hash_set.ava) | [Ignore duplicate receipts](hash-set.ava) | [Compare attendance at two sessions](hash-set-algebra.ava) |

Each program returns 42. Its tests inspect the intermediate results, too. Use `run` for the entry point and `test` for the additional scenarios. From a fresh companion checkout, build the compiler beside its matching `lib` directory.

```sh
cc -std=c17 -Wall -Wextra -Werror -pedantic ava.c -o ava
./ava eval examples/collections/array-list.ava
./ava eval examples/collections/array-list-history.ava
./ava eval examples/collections/hash-map.ava
./ava eval examples/collections/hash-map-counts.ava
./ava eval examples/collections/hash-set.ava
./ava eval examples/collections/hash-set-algebra.ava
./ava test examples/collections/hash-set-algebra.ava
sh examples/collections/check.sh
```

Try changing one operation in each pair.

* In the [history](array-list-history.ava), pop before saving the current state. A failed append would lose the entry we wanted to undo.
* In the [route counter](hash-map-counts.ava), remove the tie rule and reverse the arrivals. The same frequencies can now produce different winners.
* In [attendance](hash-set-algebra.ava), swap the two inputs. The union and intersection keep their sizes. The number of morning-only visitors can change.

For more examples, follow the four parts below. The [complete scanner](report.ava) uses all three types together.

Expect the [suite](check.sh) to report 84 passing tests and 49 expected diagnostics. The script checks a missing required lookup separately and runs the [separate clients](check-boundary.sh). It builds Linux x86-64 programs on both hosts and executes them on Linux x86-64. Set `AVA` to an absolute compiler path to use a separate build with its own matching library.

## A · Can the fifth token fit?

Read `21 + 2` and then `1`. The first chunk yields four tokens. The fifth token makes the list grow. The second occurrence of 2 belongs to byte **5** of the input and position **3** in the list. Which number would you print in a diagnostic?

Start with [the scanner](scanner.ava) and [the cost of successive reservations](reservation-cost.ava). The latter returns 124, the number of old entries moved by doubling through capacity 128. Follow [the provider](provider.ava) into [the buffer](buffer.ava), then [grow a list](growth.ava). Give an allocator once, at construction.

```ava
var numbers = ArrayList[i32].init() with (allocator = arena)
numbers.append(19)?
numbers.append(23)?
```

The fragment belongs in a function returning a compatible `Result`. Compare [consuming and recovering a refused item](edit.ava), [ordered and unordered removal](edit.ava), [zero-sized elements](empty-elements.ava) and [clearing without surrendering capacity](clear.ava). A bump arena can retire a grant without moving its cursor back.

## B · What can a reader keep?

Compare [a borrowed window](windows.ava) with [a required index](places.ava). A required lookup must find a live element. Use `get` for a recoverable copy of a copyable item or `get_ref` for a loan. Try [the three walks](walks.ava) and predict when the owner can grow again. Compare [evidence for two applications of a trait](append.ava) with [inferred bounds](evidence.ava). Try [a success type inferred through error propagation](inference.ava).

## C · How does a key survive deletion?

Trace [a cluster that wraps](collisions.ava) and [the seventh admission](table.ava). A vacant slot ends a search. Deleting the wrong entry without moving its neighbours can hide a key that is still present. Use [the visits](visits.ava) to distinguish visiting every entry once from merely retiring every box. An application cannot depend on hash table traversal order.

## D · Which result should we check?

Follow [a lazy walk](lazy.ava), [conversion](conversion.ava) and [nested storage](nested.ava). Compare [two outcomes of a call](outcome.ava) before resetting the candidate's arena. Run [the full scanner](report.ava) with all eight splits of `21 + 21`. Then try `11 + 31` and `19 + 23`. All three give 42. Their first repeated offsets are (0, 5), (0, 1) and none.

[The workload](workload.ava) compares reserving 100 places with growing to 128. On Linux x86-64 use `./ava bench examples/collections/workload.ava --batch 128 --warmup 2 --samples 5 --raw`. Check the sums and reservation counts before interpreting any timings.

Read [the hash and equality contract](../../lib/std/collections/internal/hash_key.ava), [the iterator and destination contracts](../../lib/std/collections/internal/iterator.ava), [the storage operations](../../lib/std/memory/memory.ava) and [the index roles](../../lib/core/indexing.ava) together. [Deliberately invalid programs](errors) belong to the diagnostic checks. Keep them separate from the examples you expect to run.

## E · Which job should run next?

Import the common names from [std/collections](../../lib/std/collections/collections.ava). Select a bounded version with `import "std/collections/fixed" as fixed` and put its usable capacity last. Choose the provider once for a growable collection. For generic algorithms use the independent [traits](../../lib/std/collections/traits/traits.ava).

| Behaviour | Growable examples | Inline examples |
| --- | --- | --- |
| Ordered edits | [List or ArrayList](array-list.ava), [LinkedList](linked-list.ava) | [fixed.List](fixed-list.ava) |
| Newest first | [Stack or ArrayStack](array-stack.ava), [LinkedStack](linked-stack.ava) | [fixed.Stack](fixed-stack.ava) |
| Oldest first | [Queue or ArrayQueue](array-queue.ava), [LinkedQueue](linked-queue.ava) | [fixed.Queue](fixed-queue.ava) |
| Both ends | [Deque or ArrayDeque](array-deque.ava), [LinkedList](linked-list.ava) | [fixed.Deque](fixed-deque.ava) |
| Membership | [Set or HashSet](hash-set.ava) | [fixed.Set](fixed-hash-set.ava) |
| Lookup | [Map or HashMap](hash-map.ava) | [fixed.Map](fixed-hash-map.ava) |
| Root first | [BinaryHeap](binary-heap.ava) | [fixed.BinaryHeap](fixed-binary-heap.ava) |
| FIFO ties | [StableHeap](stable-heap.ava) | [fixed.StableHeap](fixed-stable-heap.ava) |
| Priority and payload | [PriorityQueue or HeapPriorityQueue](priority-queue.ava) | [fixed.PriorityQueue](fixed-priority-queue.ava) |

Start with `from_array` or copy a borrowed input using `from_slice`. Move an owned stream with `from_iter`. Read a [list prefix or both runs of a wrapped ring](live-slices.ava) through a checked `Slice[T]`. To populate an ordinary writable array use `copy_into`. Its short-output check precedes the first write.

Compare [returning a rejected box](transfer-jobs.ava) with stopping at capacity using `fill_from`. A bounded refusal reports `InsertError.Full`. A reservation failure during insertion retains its cause inside `InsertError.Allocation`. Replacement in a full table can still succeed. Check `bucket_count()` for physical positions and `capacity()` for the distinct entry limit.

Run `./ava test examples/collections/scheduler.ava`. Watch `filter`, `copied`, `map`, `enumerate` and `reduce` operate on a single stream of work. The order and batch lengths distinguish schedulers that all return 42. Run `sh examples/collections/check.sh` to include the private serial-boundary test and deliberately invalid clients.
