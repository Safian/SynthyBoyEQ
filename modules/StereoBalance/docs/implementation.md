# StereoBalance — baseline implementation

Computes gains at control rate; apply each to its channel. OutputProcessing owns gain smoothing, channel swap and monitor routing.

[Public API / source](../include/StereoBalance/StereoBalance.h) · [Test source](../tests/test.cpp). This is a scalar host baseline, not a production optimization decision. No MPC validation yet.
