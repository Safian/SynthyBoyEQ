# Oversampling — mathematical / formal model

Zero-stuff and scale by L, interpolate with a DC-normalized FIR with cutoff 0.45/L cycles/high-rate sample, apply f, low-pass and decimate at phase zero. Length 32L+1; both FIR group delays add to 32 base samples. Ratio 1 has zero delay.

[References](references.md) · [Implementation](implementation.md)
