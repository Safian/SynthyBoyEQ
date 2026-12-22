# Integration tests

[AnalyzerMatchWorkflow](tests/AnalyzerMatchWorkflow.cpp) exercises the public [EQEngine](../plugin/EQEngine/README.md), [SpectrumAnalyzer](../modules/SpectrumAnalyzer/README.md) and [EQMatch](../modules/EQMatch/README.md) contracts. It uses actual host-generated analyzer packets, selects pre-EQ and external sources and captures a known level difference. It is run by the root CMake/CTest configuration. This is not an MPC SDK or hardware test.

[Realtime20](tests/Realtime20.cpp) exercises listen, exact output event boundaries, partition invariance, latency-aligned analysis, external spectral detection, fixed-budget full recall/undo/redo, heap allocation probes and concurrent control/audio/analyzer ownership. [UpstreamSceneContract](tests/UpstreamSceneContract.cpp) is an opt-in compile test against the pinned external scene header; see [reuse audit](../platform/MPC/UI/Compatibility/upstream-audit.md).

[Automation21](tests/Automation21.cpp) checks the extended prepared events, invalid-event atomicity, partition invariance and C++ heap probes. [HostLatency21](tests/HostLatency21.cpp) checks negotiated latency switching, scheduled same-latency transitions, analyzer epochs, history and concurrent handoffs. [Codec fixture test](../modules/EQMatch/tests/file_capture.cpp) exercises actual compressed files through the optional decoder.
