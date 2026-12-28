# Rendering

Consume versioned telemetry, clip to assigned plot, reuse buffers and stop updates when hidden. Data contract: [SpectrumAnalyzer](../../../../../../../modules/SpectrumAnalyzer/README.md)

0.2.0 host adapter: Shows supplied calibrated analyzer dB bins on a log-frequency grid, each point as the highest of its bins ([LogPoints](../../../../../../../modules/SpectrumAnalyzer/include/SpectrumAnalyzer/LogPoints.h)), and delegates scene emission to CurveRenderer. No FFT, smoothing or independent analysis implementation. Actual upstream scene presentation and interaction remain unverified.
