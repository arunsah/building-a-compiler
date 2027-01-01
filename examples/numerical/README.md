# Numerical programming and training

Start in the repository root with the [language guide](../../README.md#numerical-programming).
Run any example directly. The last two lines below use the same sequence.

```sh
./ava run examples/numerical/array.ava
./ava run examples/numerical/model.ava
./ava run examples/numerical/default.ava --seed 42
AVA_SEED=42 ./ava run examples/numerical/default.ava
```

## Follow one training step

[Fit a line](fit.ava) records a scalar graph for two observations.
For x = −1 and 1, the targets are −1 and 3. Starting at w = b = 0 gives
(1² + 3²)/2 = 5. The two input nodes reappear in each prediction.
Call `value_and_grad` before updating the store. After eight Adam steps
at rate 0.25 the loss is about 0.2144. Try a smaller rate or change `steps` from 8 to 16.
The final check assumes the original settings.

[Train a nested network](model.ava) uses a different objective.
The encoder computes h = 3w + b₁. The head computes y = wh + b₂.
Both layers hold a key to the same weight. For the hand calculation in
[nested.ava](nested.ava), w = 2 and the biases are 1 and −1. Then h = 7,
y = 13 and L = (y − 10)² = 9. The two uses of w contribute 36 and 42.
The gradient is 78. Subtracting 78/256 once leaves w = 1.6953125.
Updating once per layer would leave 1.390625 and increase the loss.

Create one `Owners` in the top-level trainer and pass it into each model constructor as in [model.ava](model.ava). Use one `Owners` counter for every store whose keys may meet. Independent
counters can issue identical numbers. A key includes the issuing store
number, slot and generation. Replacing a slot invalidates the old key.
Take a fresh revision before each forward pass. An update made from an
old revision fails. A model owns the f32 master parameters. The optimiser
owns its own moments. Initialise a new optimiser after replacing a slot.

## Choose a calculation

| Goal | Program | Observation |
|---|---|---|
| Infer a common width | [join](join.ava) | Reverse the branches or rows. Each sum stays 400. |
| Choose overflow behaviour | [scalar](scalar.ava), [precision](precision.ava) | Compare checked, saturating and wrapping powers. Exercise signed zero, ties, subnormals and large angles. |
| Pass a variable number of arguments | [pack](pack.ava) | A custom method gives 3, 6, 10 and 15 with different argument counts. |
| Work on fixed arrays | [array](array.ava) | Use `*` for pairs of elements. Import `ArrayMath` for methods such as `a.square().sqrt()`. |
| Compose square transforms | [matrix](matrix.ava) | The `MatrixProduct` trait gives `a.matmul(b)`, `a × b` and `a \|*\| b` on matrix wrappers. Use `math.matmul(a,b)` directly for rectangular arrays. |
| Handle a strided output | [broadcast](broadcast.ava), [tensor](tensor.ava) | A reversed input and a stepped destination leave the gaps alone. Masks and multi-axis sums use explicit extents. |
| Control precision | [reduce](reduce.ava) | The result can depend on grouping. Half operands widen before multiplication. |
| Avoid intermediates | [expression](expression.ava) | Import the operator traits. Chain scalar additions, subtractions, multiplications and divisions on a borrowed f32 line. A saved plan keeps its input borrowed. |
| Recover from overflow | [progress](progress.ava) | The byte-square kernel preserves the entire destination by default. KeepProgress writes the successful prefix. |

Fixed array operations evaluate eagerly. Use caller-supplied destinations
for large inputs. For a rank-two view, use `math.broadcast_add_into`.
For other ranks, `math.broadcast_into` accepts one-dimensional storage
views and shapes. Missing leading axes count as one. Each pair of extents
must match or include a singleton. A singleton paired with zero produces
zero. `sum_axes_into` resolves negative axes against the original rank.
Set `keepdims = true` to replace reduced lengths with one. Supply the
expected output shape and storage. Check the Result before reading it.

A contiguous input can supply a flat view. Arbitrary dense ranks use
explicit shapes. A line may have a nonunit or negative stride. Use
`math.matmul_into` directly for strided matrices. With one column of
spare f32 storage, `math.matmul_packed_into` returns false if the scratch
is too short and leaves the output alone. Both products accumulate in
the same order. The packed variant has no guaranteed speed advantage.

## Draw samples

| Goal | Program |
|---|---|
| Supply an application stream automatically | [context](context.ava), [default](default.ava) |
| Handle seed errors yourself | [seed](seed.ava) |
| Combine application memory and sampling | [launch](launch.ava) |
| Derive a stream and replay a position | [random](random.ava), [streams](streams.ava) |
| Compare fixed, allocated and strided fills | [streams](streams.ava) |

One Philox4x32-10 counter position represents one sample. Rejection
attempts use separate blocks at that position. Normal samples use the
polar transform, with no spare value kept between calls. Version 1
snapshots contain the seed and next position. Start a fresh stream before
the 64-bit counter wraps. Derive named streams from the root key, independent
of its current position. Use the same name and seed to replay a stream.

For f16 or bf16 uniform fills, choose endpoints exactly representable in that type. Invalid endpoints produce NaN without advancing the stream. An invalid Bernoulli probability returns false without drawing. Use `rng.try_bernoulli(p)` to distinguish invalid input from a negative draw.
Use finite bounds with low < high, a nonnegative finite standard deviation
and a probability in [0,1]. `normal_into` and `uniform_into` validate
parameters before drawing. The direct scalar methods return NaN for
invalid normal or uniform parameters. Use `between(low, high)` for an
optional signed sample in a half-open range. `below(n)` requires n > 0.
For a reproducible test, initialise a local generator from an explicit seed.

## Check derivatives and updates

| Goal | Program | What to compare |
|---|---|---|
| Forward mode | [dual](dual.ava), [generic](generic.ava) | x² + 2x at x = 3 gives 15 and derivative 8. Use Pointwise for named operations on several types. |
| Scalar reverse mode | [neuron](neuron.ava), [batch gradient](batch_gradient.ava) | Compare the graph with central differences and check both sides of ReLU. |
| Matrix reverse mode | [record](record.ava), [tape](tape.ava) | Compare one-shot differentiation with a reusable recording and a supplied upstream gradient. |
| Linear layer | [affine](affine.ava) | Compare explicit backward kernels with the scalar graph. The regularised gradients are 4.5, 5.5 and 3. |
| Numerical stability | [stability](stability.ava) | Check scaled gradients, invalid logarithms, masking and large finite means. |
| Stable losses | [logits](logits.ava) | Check both very unlikely and very likely target classes. GELU uses the tanh approximation. |
| Masking and dropout | [layers](layers.ava), [sequence](sequence.ava) | Skip padding before reading labels. Reuse the forward mask in backward. Evaluation leaves the stream alone. |
| Mixed precision | [regression](regression.ava), [training](training.ava) | Compare f16 and bf16 updates with an f32 master. Sum contributions before dividing by the valid count. |
| Parameter identity | [store](store.ava), [nested](nested.ava) | Reject stale and foreign handles. Step each shared parameter once. |
| Optimisation | [optim](optim.ava), [fit](fit.ava) | Check clipping, frozen values, skipped updates and Adam. Pass nonzero decay for AdamW. |

The tape records explicit operations on nonempty f32 matrices. Inputs are
copied at recording time. A tape with capacity `Tape[8,24]` holds eight
operations and 24 scalar cells for primal values plus 24 for adjoints.
Node numbers belong to the tape that issued them. The graph and tape
are separate from ordinary inference. They do not transform arbitrary
source code. For dropout, save an explicit mask and multiply by it in
both directions. ReLU and absolute error choose the zero slope at zero.

## Repeat the checks

```sh
sh examples/numerical/check.sh
```

The script interprets each program, builds it and runs the broadcast
tests and rejection controls. On Linux x86-64 it also executes each
generated binary and compares its output to the interpreter. All programs
must exit successfully. The deliberate borrow error in
[saved-operator.inc](saved-operator.inc) must be rejected.
