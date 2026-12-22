# Mathematics

Linear gain g=10^(dB/20); polarity multiplies by ±1. The input gain precedes the EQ; the output gain combines explicit compensation and output gain in dB. Stereo coordinate math belongs to [StereoWidth](../../StereoWidth/docs/mathematics.md); limiter and dither own their respective algorithms. Global bypass output is (1−w)·dry_delayed+w·wet, with dry delay matching the enabled limiter latency. ParameterSmoother owns the ramp. No EQ correction gain-scaling semantics are implied by audio gain.
