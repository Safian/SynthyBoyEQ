# StereoProcessing — baseline implementation

Per-section scalar routing; no linking or band split UI. Fixed topology until stopped reconfiguration.

[Public API / source](../include/StereoProcessing/StereoProcessing.h) · [Test source](../tests/test.cpp). This is a scalar host baseline, not a production optimization decision. No MPC validation yet.

`selectComponents` and `processSelected` are the shared public helpers for detector extraction and correction-only routing. Nonselected channels contribute zero instead of passing through; M/S uses the same normalization as the static routed filter.

`RoutedBiquad::process` over a block expects mid and side already split for these placements, so that a cascade converts once.
