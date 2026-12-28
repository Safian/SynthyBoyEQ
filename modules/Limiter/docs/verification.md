# Verification

[Tests](../tests/test.cpp) cover exact sliding maxima, sample-peak impulse latency and linked gain, randomized bounded output across link/lookahead settings, bypass, a phase-offset quarter-rate tone demonstrating interpolated overshoot, and direct measurement of the actual true-peak output with the modeled estimator on tones/random data over link/lookahead combinations. See host evidence.

The Release test compares the audible output and reduction readouts with the closed-form response to one hot sample followed by a low-level plateau. At 44.1, 48 and 96 kHz with 0%, 50% and 100% link, it checks the rounded 1 ms delay, the smoothed attenuation, and exponential recovery through one 20 ms time constant. Linear output and reduction in dB each agree within 1e-12 absolute.

A host regression supplements the internal interpolation-model check with an analytic quarter-sample-rate sine. It covers eight input phases at 44.1, 48 and 96 kHz. The raw detector agrees with the exact sampled 8× grid peak within 0.002 absolute. For limited output, the last steady-state four-sample period is independently reconstructed as a trigonometric polynomial and measured on a separate 4096-point phase grid. The −6 dB ceiling held within 1e-12 across this fixture. A separate impulse test checks that reserving output sample error lowers the True Peak target without changing delay.

Sines of 50 Hz, 1 kHz and 15 kHz just under the threshold must pass True Peak mode unchanged within 1e-12. Before the detector read the interpolated peak, a 50 Hz sine at −6 dB came out at −8.7 dB with a −1 dB threshold.

A host probe sent white noise at up to four times full scale, one start for each of 20 seeds, through six lookaheads. Without lookahead a one-sample attack exceeded the ceiling by up to 0.35 dB. With the attack spread over 4 and 8 samples the highest peak without lookahead was −0.11 and −0.16 dB relative to the ceiling, before the 0.2 dB margin was added.

The attack test sends a peak 10 dB above the threshold through 5 ms of lookahead at 44.1 kHz and bounds the largest change of gain between two samples. A host probe measured 0.0071 in Sample Peak and 0.0072 in True Peak mode for a gain that falls from 1 to 0.28. The previous one-sample attack changed by 0.72.

## Independent post-dither true-peak check

The [probe](../benchmarks/post-dither/render.cpp) sends stereo through the production EQEngine with a −6 dB threshold and ceiling in True Peak mode. The original cases exercise a phase-offset quarter-rate tone, a two-tone signal and deterministic broadband input with 1 ms lookahead. The stress cases add a near-Nyquist tone and signed pulses and run broadband, tone and pulses across 0/20 ms lookahead, 0/100 ms release and 0%/100% link.

The [runner](../benchmarks/post-dither/measure.py) checks the final float output at 44.1, 48 and 96 kHz with two independent meters. FFmpeg 9.1 EBU R128 `loudnorm` reports `input_tp` at 192 kHz. SciPy 1.13.1 `resample_poly(audio,16,1,axis=0)` reconstructs a separate 16× grid and reports its maximum absolute value relative to full scale. [FFmpeg filter reference](https://ffmpeg.org/ffmpeg-filters.html#loudnorm)

| Dither | Cases per meter | Highest FFmpeg peak | Highest SciPy 16× peak |
| --- | ---: | ---: | ---: |
| Off | 81 | −6.10 dBTP | −6.0527 dB |
| 16-bit | 81 | −6.10 dBTP | −6.0526 dB |
| 24-bit | 81 | −6.10 dBTP | −6.0527 dB |

Both meters passed all 243 cases against the −6 dBTP ceiling. In the original broadband case the FFmpeg peaks were −6.29, −6.31 and −6.31 dBTP in sample-rate order. Without the 0.2 dB margin the worst SciPy result was −5.85 dB: white noise without lookahead, at 0 ms Release. The probe renders 100 ms of silence after the signal, because a delayed signal cut off at full level overshoots in every meter.

This holds for these two meters. A reconstruction filter that passes everything up to Nyquist reads more: with a 6400-tap filter full-band white noise reached −4.3 dB. True-peak meters do not resolve that range. At baseline `55ef8f2` the same broadband case measured −5.00, −5.00 and −5.11 dBTP with all three settings. Its undithered SciPy peaks were −5.18, −5.18 and −5.30 dB relative to full scale.

On a little-endian host with FFmpeg on PATH and SciPy installed, run from the project root:

```sh
cmake -S modules/Limiter/benchmarks/post-dither -B /tmp/LimiterPostDither -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/LimiterPostDither --target render_limiter_probe
python3 modules/Limiter/benchmarks/post-dither/measure.py /tmp/LimiterPostDither/render_limiter_probe --stress
python3 modules/Limiter/benchmarks/post-dither/measure.py /tmp/LimiterPostDither/render_limiter_probe --stress --meter polyphase
```

The runner exits nonzero when an independent result exceeds the fixture ceiling. It is an opt-in measurement, separate from the module's CTest. Device callback cost is tracked in the release plan.
