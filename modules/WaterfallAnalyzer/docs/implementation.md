# Host baseline

[Public API](../include/WaterfallAnalyzer/WaterfallAnalyzer.h) consumes [SpectrogramAnalyzer](../../SpectrogramAnalyzer/README.md)'s canonical timestamped history. No duplicate FFT or history ring. Slice age is measured in seconds from actual timestamps; optional display-only decay reduces shown dB. Perspective/angle and GPU drawing remain UI responsibilities. This is not a measurement of a physical decay constant. [Tests](../tests/test.cpp).
