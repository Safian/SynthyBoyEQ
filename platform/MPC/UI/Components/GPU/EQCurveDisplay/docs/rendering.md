# Rendering

Consume versioned telemetry, clip to assigned plot, reuse buffers and stop updates when hidden. Data contract: [ParametricEQ](../../../../../../../modules/ParametricEQ/README.md)

0.2.0 host adapter: Samples diagonal transfer magnitude on a log-frequency grid and delegates scene output to CurveRenderer. This is a design/diagonal response, not the realized full stereo matrix or advanced gain. Actual upstream scene presentation and interaction remain unverified.
