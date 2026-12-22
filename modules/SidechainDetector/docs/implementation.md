# SidechainDetector — baseline implementation

One mono detector path per channel supplied by caller. Optional linked filter precedes optional HPF/LPF; detailed output supplies the filtered sample for future audition routing and the envelope from [EnvelopeFollower](../../EnvelopeFollower/README.md). Caller selects source and channels; [DynamicEQ](../../DynamicEQ/README.md) composes linked stereo detection. Host external buses, UI listen routing and live configuration remain pending.

[Public API / source](../include/SidechainDetector/SidechainDetector.h) · [Test source](../tests/test.cpp). This is a scalar host baseline, not a production optimization decision. No MPC validation yet.

Optional automatic timing forwards the existing [EnvelopeFollower](../../EnvelopeFollower/README.md) contract. No duplicate detector timing law.
