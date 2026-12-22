# EnvelopeFollower — baseline implementation

Peak and exponentially weighted RMS envelope; zero milliseconds means instantaneous. RMS mode squares finite input with overflow guard, uses energy-domain timing, and takes the square root. See [mathematics](mathematics.md) and [product parameter contract](../parameters.json). Optional adaptive timing uses the candidate described in the mathematics document. It preserves manual settings and does not compute exponentials in the sample loop.

[Public API / source](../include/EnvelopeFollower/EnvelopeFollower.h) · [Test source](../tests/test.cpp). This is a scalar host baseline, not a production optimization decision. No MPC validation yet.

[LevelReference](../include/EnvelopeFollower/LevelReference.h) supplies the reusable signed reference and exponential mean. The coefficient is prepared once using the caller's actual update rate. Its update function assumes a finite coefficient in [0,1] from the helper and a valid caller-owned floor. No allocation or DSP policy in this utility; see [mathematics](mathematics.md).

## 0.2.1 integration contract

`applyPrepared` copies prepared coefficients and retains the current envelope where detector mode is unchanged. Mode changes reset incompatible detector history. See [SpectralDynamics](../../SpectralDynamics/README.md).
