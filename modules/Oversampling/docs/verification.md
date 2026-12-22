# Oversampling — verification

## Targeted baseline checks

Impulse peak equals declared latency for each supported ratio; steady DC amplitude error below 1e-5; unsupported ratio rejected; 11 kHz cubic test at 48 kHz requires the folded 15 kHz component at 2x and 4x to be less than 5% of the 1x reference.

The Release test also compares the 2× and 4× streaming paths with a stateful cubic transfer with offline convolution over a two-tone, zero-padded input. The reference forms the two FIR stages on separate high-rate arrays, applies the same stateful cubic between them and selects phase-zero output. Every output agrees within 2e-14 absolute, including startup and decay. The test verifies one callback per high-rate sample and repeats the vector after reset. The cubic uses the previous interpolated sample, so the check also exercises callback order and decimation of a stateful transfer.

[Executable test](../tests/test.cpp) · [Executed host evidence](../../../docs/engineering/host-validation.md).

## Production acceptance

See [remaining tasks](../../../TODO.md), [benchmark plan](benchmarks.md) and [global verification policy](../../../docs/engineering/verification.md). The targeted tests do not establish production accuracy, target performance or real-time deadlines.
