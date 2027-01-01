# SidechainDetector — baseline implementation

One mono detector path per channel supplied by caller. Optional linked filter precedes optional HPF/LPF; detailed output supplies the filtered sample for audition routing, the level before attack and release (what a gain law reads) and the envelope with them (what a meter or a reference reads), both from [EnvelopeFollower](../../EnvelopeFollower/README.md). Caller selects source and channels; [DynamicEQ](../../DynamicEQ/README.md) composes linked stereo detection. Host external buses, UI listen routing and live configuration remain pending.

[Public API / source](../include/SidechainDetector/SidechainDetector.h) · [Test source](../tests/test.cpp). This is a scalar host baseline, not a production optimization decision. No MPC validation yet.

`filter` and `filterStereo` run the filters alone over a block of finite samples, for one detector or two with the same settings; the caller follows the level with [EnvelopeBank](../../EnvelopeFollower/docs/implementation.md), set up from `follower()`.

Optional automatic timing forwards the existing [EnvelopeFollower](../../EnvelopeFollower/README.md) contract. No duplicate detector timing law.
