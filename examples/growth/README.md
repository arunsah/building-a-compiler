# Three frames and a memory budget

Run `sh examples/growth/check.sh` from the root. The [small camera](small.ava) counts changing pixels across three 32 × 32 frames. The previous frame stays in the parent. A scratch child borrows space for the input and mask. The second segment is acquired once and reused. The final zero means the third frame matches the second.

```sh
./ava run examples/growth/small.ava
./ava run examples/growth/small.ava --arena 2KiB
./ava run examples/growth/retain.ava --memory 32MiB
```

The fixed 2 KiB parent cannot supply both backing grants. The last program keeps an old view across a 9 MiB reservation and prints `42 23`. It never reads the uninitialised reservation.

On Linux x86-64, run the full [4K version](camera.ava) as a native executable. Each grayscale image requires 8,294,400 bytes.

```sh
./ava build examples/growth/camera.ava -o camera && ./camera
```

Expect 2,073,600, 4,147,200 and 0 changes. Both image dimensions are fixed here. For external data validate the dimensions and their product before allocating. See [the allocator exercises](../segments/README.md) for nesting, release failures, a parser and a training loop.

## What did growth cost?

Run [the policy comparison](policy.ava) with `./ava run examples/growth/policy.ava`. Each row reports initial target, upstream grants, backing bytes, payload capacity, used bytes, peak reserved, alignment gaps and largest current fit. The requests are 3, 4, 6 and 20 bytes. An initial target of 56 pays for a single header, 8 starts a doubling sequence, and 0 asks for exact payloads. These counts exclude any alignment padding in the provider itself.

[The record control](packed.ava) puts a reference to an older allocation beside a fixed array in a record. It prints `sum 42` and exits with status 42. Run it with `./ava eval examples/growth/packed.ava` to see both the output and the result.
