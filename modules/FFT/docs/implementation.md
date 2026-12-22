# FFT implementation

The complex double transform uses precomputed twiddles and a permutation allocated at construction. Forward and inverse butterfly loops fuse pairs of radix-two stages and use explicit scalar arithmetic with the direction decided before the loop. Transform execution is in place and allocation-free.

The real transform packs even and odd time samples into a complex buffer of half the original length. It reconstructs the nonnegative frequency bins, with DC and Nyquist stored separately. Its inverse accepts edited bins and returns interleaved even and odd samples in the packed buffer. The caller supplies distinct preallocated buffers. Supported real lengths are powers of two from 4 to 65536.

[Public API](../include/FFT/FFT.h) · [Test source](../tests/test.cpp) · [Verification](verification.md)
