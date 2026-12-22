# StereoWidth — baseline implementation

Caller validates finite audio and width domain from parameter schema; OutputProcessing converts the gains from dB and smooths the targets.

[Public API / source](../include/StereoWidth/StereoWidth.h) · [Test source](../tests/test.cpp). This is a scalar host baseline, not a production optimization decision. No MPC validation yet.

`stereoTransform` supports independent linear M/S gains and width and uses the public coordinate transform of [StereoProcessing](../../StereoProcessing/README.md); the parameter contract is generated from [parameters](../parameters.json).
