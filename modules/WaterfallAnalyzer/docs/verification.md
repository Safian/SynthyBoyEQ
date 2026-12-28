# Verification

[Tests](../tests/test.cpp) verify shared history, physical time, decay and out-of-range ages. At 44.1, 48 and 96 kHz and strides 1 through 8, the reference uses a 512-sample hop and known gaps of zero, three and four strides. Tests check all three retained slices, clear, timestamps above 2³⁴, 0, 12 and 60 dB/s within 2e-6 dB, saturation at −300 dB and unchanged raw history after saturation. Apple Clang 21 C++17 -O3 on arm64 macOS passed.

The [MPC adapter](../../../platform/MPC/SDKAdapter/include/SDKAdapter/AnalyzerScene.h) takes its waterfall rows from `waterfallSlice`; its [tests](../../../platform/MPC/SDKAdapter/tests/test_analyzer_scene.cpp) check the decay of a row at quarter speed and the projection depth.
