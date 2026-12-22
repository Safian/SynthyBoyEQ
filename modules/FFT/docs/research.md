# FFT comparison

The same portable radix-2 implementation is used in host and target builds. Compare against direct complex summation with reduced arguments and a closed-form half-period impulse. Direct summation has quadratic cost and serves as a reference only. No target-specific kernel is present or claimed. See [measurements](benchmarks.md).
