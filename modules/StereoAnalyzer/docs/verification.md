# Stereo analysis verification

[Tests](../tests/test.cpp) cover mono, antiphase, one silent channel, silence, reset and the 80 ms exponential power average at its half-life. The unwindowed frame readout remains instantaneous. Quadrature tones at bins 1, 23, 127, 900 and 1023 and two deterministic noise channels are compared with the [independent reference](research.md), including DC and Nyquist. The checks bound peak absolute power and frame RMS errors by 1e-12, and display dB error above −100 dB by 1e-6. The display comparison uses the power conversion in [AnalyzerScene](../../../platform/MPC/SDKAdapter/include/SDKAdapter/AnalyzerScene.h). It does not measure rendered pixels.

The [parameters](../parameters.json) expose averaging time to callers. The MPC path uses 80 ms, without a separate scope selector. Dependencies are the windowed SpectrumAnalyzer, PhaseCorrelation for the frame, and StereoProcessing for M/S conversion. The verification is for the analysis worker only.
