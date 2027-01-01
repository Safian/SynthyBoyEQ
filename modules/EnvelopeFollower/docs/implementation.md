# EnvelopeFollower — baseline implementation

Peak and exponentially weighted RMS envelope; zero milliseconds means instantaneous. RMS mode squares finite input with overflow guard, averages over the window of the parameter contract, takes the square root and applies attack and release to that. `process(x,input)` also returns the level before attack and release. See [mathematics](mathematics.md) and [product parameter contract](../parameters.json). Optional adaptive timing has the two-stage release described in the mathematics document. It scales the manual settings and does not compute exponentials in the sample loop. A bank passes one more state per element for the sustained stage; manual timing does not touch it.

[Public API / source](../include/EnvelopeFollower/EnvelopeFollower.h) · [Test source](../tests/test.cpp). This is a scalar host baseline, not a production optimization decision. No MPC validation yet.

[LevelReference](../include/EnvelopeFollower/LevelReference.h) supplies the reusable signed reference and exponential mean. The coefficient is prepared once using the caller's actual update rate. Its update function assumes a finite coefficient in [0,1] from the helper and a valid caller-owned floor. No allocation or DSP policy in this utility; see [mathematics](mathematics.md). `ProgramReference` in the same header adds the start-up and pause rules for [DynamicEQ](../../DynamicEQ/README.md).

[EnvelopeBank](../include/EnvelopeFollower/EnvelopeBank.h) advances four envelopes with the settings of one follower together, and `RmsPair` the windowed RMS of two channels, over blocks of finite levels. They run in single precision with a compensation term (Kahan summation), so the small steps of a five-second release are not lost; the tests hold them within 1e-5 dB of `EnvelopeFollower`, for both detectors and both timings. [Quad.h](../include/EnvelopeFollower/Quad.h) has the four lanes (NEON or plain arrays), a root (ARM ARM, VRSQRTE and VRSQRTS) and a logarithm after the method of [Cephes `logf`](https://www.netlib.org/cephes/), with coefficients of its own. `Twin` runs two of them side by side: the second one uses the time the first one waits for its results.

## 0.2.1 integration contract

`applyPrepared` copies prepared coefficients and retains the current envelope where detector mode is unchanged. Mode changes reset incompatible detector history. A change between manual and adaptive timing continues from the larger stage. See [SpectralDynamics](../../SpectralDynamics/README.md).
