# Verification

[Tests](../tests/test.cpp) verify wraparound, newest/oldest order, dB conversion, duplicate and decreasing timestamp rejection, freeze and clear. For each history stride 1 through 8, a three-slot ring retains steps 9, 4 and 3 of a five-row input with gaps. Absolute sample positions above 2³⁴ and the corresponding dB values are compared independently. Apple Clang 21 C++17 -O3 on arm64 macOS passed.

The module stores linear bin vectors. The [MPC adapter](../../../platform/MPC/SDKAdapter/include/SDKAdapter/AnalyzerScene.h) maintains its own log-frequency rows. These tests do not establish peak placement or the display time axis under dropped input.
