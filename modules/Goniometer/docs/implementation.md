# Host baseline

[Public API](../include/Goniometer/Goniometer.h) converts bounded input sample pairs into vectorscope coordinates using [StereoProcessing](../../StereoProcessing/README.md). Select at most caller capacity, uniformly including endpoints (capacity one selects newest). Nonfinite samples map to origin. No allocations, scaling, clipping, smoothing or graphics. GPU persistence/point rendering remains separate. [Tests](../tests/test.cpp).
