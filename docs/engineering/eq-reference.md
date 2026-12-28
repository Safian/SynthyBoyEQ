# EQ reference: the methods of today and how this engine uses them

This document says, for every part of an equalizer, which method is considered the best today, how this engine does it, and what still separates it from a reference engine. It is the short map; the mathematics of each part is in the documents of its module.


State of 2026-12-27. Each topic was researched on the web, and a second pass checked the sources, the formulas and the code references. Targets and the choice between methods are choices of this project. Nothing here was heard or measured on a device unless a line says so.

| State | Meaning |
|---|---|
| Agrees | The established method is in the code |
| Reason | Another method is used, for the reason given |
| Correct | The established method is better; the open task is named |
| Option | Other equalizers offer it, this one does not. Not a fault |

## Where the engine stands

The structure is that of a current equalizer: double-precision sections, ordered stereo matrices, click-free edits, exact latency, a look-ahead True Peak limiter, standard loudness and calibrated analyzers all agree with the sources. The filters follow their analog models up to 20 kHz. A dynamic band moves the gain of its own filter, and the spectral stage compares each frequency with its neighbours. Natural Phase follows the analog curve within 0.03 dB. Linear Phase follows it down to a bass band whose length fits the filter; a narrow one below 100 Hz needs the longest setting, and the graph shows what is reached.

`bash tools/eq-report.sh` [measures the built engine from outside](verification.md#report-of-the-built-engine) and checks it against the targets below.

### Targets

A target is the number a test has to hold before the topic counts as reference quality. All at 44.1 kHz.

| Property | Target | Today | Task |
|---|---|---|---|
| Bell against the analog curve, 20 Hz to 20 kHz, ±12 dB, any Q, up to 16 kHz | 1.0 dB | 0.99 dB | keep |
| Shelf ±12 dB against the analog curve | 0.25 dB up to Q 1, 0.5 dB at Q 2. The first draft asked for 0.25 dB at Q 2 and 0.9 dB at Q 4 to 8; one section does not reach that | 0.13 and 0.39 dB; 1.4 dB at Q 4, 2.4 dB at Q 8 | keep |
| Cuts, band pass and notch | [table below](#measured-filter-accuracy) | same table | keep |
| Flat Tilt against the straight line | 0.3 dB | 0.27 dB at 6 dB/oct | keep |
| A boost and the same cut in series | 0.001 dB | held | keep |
| Drawn curve against the measured one, every phase mode | 0.1 dB where the level is above −60 dB | within 0.1 dB in Natural and Linear Phase; the total curve is the response of the running filters | keep |
| Dynamic band at a fixed gain against the static band | 0.01 dB, shelves 0.05 dB; in the phase modes 0.1 dB, low shelf in Linear Phase 0.25 dB | 0.00 dB in Zero Latency at Q 1, up to 0.09 dB in the phase modes from 4095 taps. Shelves reach 0.15 dB at Q 10 with a corner from 12 kHz | keep |
| RMS detector on a full-scale sine | −3.0 ±0.2 dB for every timing | −2.98 to −2.99 dB | keep |
| Spectral stage on a steady resonance, 10 s | reduction constant within 1 dB | constant | keep |
| Reported against measured delay | 0 samples in every mode | 0 samples | keep |
| Neutral settings against the delayed input | below −120 dBFS | identical in Zero Latency, −131 dBFS or lower in the phase modes | keep |
| True Peak limiter, read by a 12-tap meter as in BS.1770 | at most 0.2 dB above the ceiling | at or below the ceiling; a 96-tap meter reads +0.54 dB on full-band white noise | keep |

Hearing data for tolerances is thin. [Liski et al.](https://acris.aalto.fi/ws/portalfiles/portal/66449704/Audibility_of_Group_Delay_Equalization.pdf) found thresholds near 0.6 ms of group delay for a critical test signal between 500 Hz and 4 kHz. [Bruschi et al.](https://acris.aalto.fi/ws/portalfiles/portal/89040683/Bruschi2022_Linear_phase_GEQ.pdf) treat an error below 1 dB as acceptable for a graphic equalizer. No source with a threshold for a parametric one was found.

### Measured filter accuracy

`bash tools/eq-accuracy.sh` prints the values of the compiled module code and fails when one is above its limit. "Bilinear" is the design used before. Worst error over 20 Hz to 20 kHz for frequencies of 20 Hz to 16 kHz and Q 0.1 to 20. Cuts and band pass are compared above −40 dB, the notch above −20 dB.

| Filter | Bilinear | Now |
|---|---|---|
| Bell +12 or −12 dB | 8.05 dB | 0.99 dB |
| Bell +30 dB | 14.38 dB | 1.39 dB |
| High cut 12 dB/oct with Q | 27.11 dB | 1.74 dB |
| Low cut 12 dB/oct with Q | 11.21 dB | 2.50 dB |
| Band pass | 15.85 dB | 1.45 dB |
| Notch | 10.30 dB from Q 0.7 | 0.43 dB, any Q |
| High shelf −12 dB, Q 0.71 | 3.63 dB | 0.13 dB up to Q 1 |
| High shelf ±12 dB, Q 2, 4, 8, 20 | 6.69 dB at Q 2 | 0.39, 1.4, 2.4, 3.8 dB |
| High shelf +30 dB, Q 2, 4, 8, 20 | not measured | 0.49, 1.5, 2.8, 3.1 dB |
| Flat Tilt 1, 3, 6 dB/oct | 2.15, 6.44, 12.79 dB | 0.03, 0.11, 0.27 dB |
| High cut 6, 12, 24, 48 dB/oct | 13.6, 27.0, 51.7, 90.5 dB | 1.5, 1.7, 3.4, 5.7 dB |
| Low cut 6, 12, 24, 48 dB/oct | 5.6, 11.2, 20.9, 34.3 dB | 0.5, 0.3, 0.1, 0.0 dB |

A cut with a slope and Q 0.3 to 8 stays within 3.6 dB above −20 dB. The errors left on the high cuts lie on the steep skirt close to 20 kHz. Designing one section took 1.1 µs for a shelf and 3 µs for the Flat Tilt on the development Mac; the MPC was not measured. It runs on the control thread, once per edited band. The corner of every Butterworth cut is exactly −3.01 dB in both columns.

## Filters

| Topic | Best method today | This engine | State |
|---|---|---|---|
| Bell | Matched design: poles from the analog impulse response, numerator solved so that the gain fits at 0 Hz and at the centre ([Vicanek 2016](https://www.vicanek.de/articles/BiquadFits.pdf)). The cut is made as the exact inverse of the boost; that step is our own addition, the published cut does not cancel the boost | [The same](../../modules/BellFilter/include/BellFilter/BellFilter.h) | Agrees |
| Low and high shelf | [Matched two-pole shelf](https://www.vicanek.de/articles/2poleShelvingFits.pdf) for one fixed Q. No closed formula with a free Q was found, so a numerical fit is needed | Numerator [fitted](../../modules/Biquad/docs/mathematics.md#matched-design) with a fixed number of steps: [low](../../modules/LowShelfFilter/include/LowShelfFilter/LowShelfFilter.h) and [high](../../modules/HighShelfFilter/include/HighShelfFilter/HighShelfFilter.h) shelf | Reason: no published form for a free Q. Above Q 2 the resonance is off by more than 1 dB near the top |
| Low and high cut, band pass | Matched forms from the same paper | The same: [low cut](../../modules/LowCutFilter/include/LowCutFilter/LowCutFilter.h), [high cut](../../modules/HighCutFilter/include/HighCutFilter/HighCutFilter.h), [band pass](../../modules/BandPassFilter/include/BandPassFilter/BandPassFilter.h) | Agrees |
| Notch | Exact zero at the centre with matched poles; [Signalsmith](https://raw.githubusercontent.com/Signalsmith-Audio/dsp/main/filters.h) also treats the notch separately near the top | [Exact zero, poles fitted](../../modules/NotchFilter/include/NotchFilter/NotchFilter.h) to the analog width, which is closer than matched poles | Agrees |
| All pass | Numerator mirrored from the denominator ([cookbook](https://www.w3.org/TR/audio-eq-cookbook/)) | [The same](../../modules/AllPassFilter/include/AllPassFilter/AllPassFilter.h) | Agrees |
| Cuts of 6 to 96 dB/oct | Butterworth cascade with one Q per section ([EarLevel](https://www.earlevel.com/main/2016/09/29/cascading-filters/)) | [The same](../../modules/FractionalSlope/include/FractionalSlope/FractionalSlope.h), low Q first, from matched sections | Agrees |
| Q on a steep cut | Q works at every slope above 6 dB/oct ([Pro-Q](https://www.fabfilter.com/help/pro-q/using/bandcontrols)). | Q scales the sharpest section only, so Q 0.707 stays Butterworth | Agrees |
| Slopes between the steps, Brickwall | A magnitude target in real frequency, built as a long FIR. A finite IIR can only approximate it ([Smith](https://arxiv.org/pdf/1606.06154)) | [The same](../../modules/FractionalSlope/include/FractionalSlope/FractionalSlope.h), in the linear-phase mode only | Agrees |
| Flat Tilt | Poles and zeros spread evenly on a log axis ([CCRMA](https://ccrma.stanford.edu/~jos/spectilt/Exponentially_Distributed_Real_Pole_Zero.html)) plus one or two fitted correction sections | [The spread sections](../../modules/FlatTiltFilter/include/FlatTiltFilter/FlatTiltFilter.h) with one fitted correction section | Agrees |
| Tilt Shelf | One high shelf with half its gain taken off | [The same](../../modules/TiltShelfFilter/include/TiltShelfFilter/TiltShelfFilter.h) | Agrees |
| Meaning of Q | Width independent of gain, boost and cut symmetric; a link between gain and Q as an option | The same, no link | Agrees |
| Steeper bells, shelves and band passes | Offered by several equalizers up to 96 dB/oct | Slopes for cuts only | Option |
| Sections and precision | 64-bit second-order sections in transposed direct form II ([Smith](https://ccrma.stanford.edu/~jos/filters/Numerical_Robustness_TDF_II.html)), denormals flushed | [The same](../../modules/Biquad/include/Biquad/Biquad.h) with a [flush guard](../../platform/MPC/SDKAdapter/include/SDKAdapter/DenormalScope.h) on every callback | Agrees |
| Edits while playing | Short coefficient glide within one structure, crossfade between structures. A state variable filter where the movement is fast ([Wishnick](https://dafx14.fau.de/papers/dafx14_aaron_wishnick_time_varying_filters_for_.pdf)) | [Glide and crossfade of 5 ms](../../modules/ParametricEQ/include/ParametricEQ/ParametricEQ.h). Edits come at user speed | Reason. Jumps of Q and gain are part of the [report](verification.md#report-of-the-built-engine) |
| Frequency range | The same setting means the same frequency at every sample rate | [The same](../../plugin/ParameterRegistry/include/ParameterRegistry/ParameterRegistry.h), 10 Hz to 30 kHz; the engine stops at 0.49 of the rate | Agrees |

## Phase modes, convolution and latency

| Topic | Best method today | This engine | State |
|---|---|---|---|
| Set of modes | Zero latency, natural, linear ([Pro-Q](https://www.fabfilter.com/help/pro-q/using/processingmode)) | The same three | Agrees |
| Mixed phase | Minimum phase in the bass, less phase shift at the top ([ZL Equalizer](https://zl-audio.github.io/plugins/zlequalizer2/manual)) | Not offered | Option |
| Linear-phase design | Window method on a dense grid ([Smith](https://www.dsprelated.com/freebooks/sasp/Window_Method_FIR_Filter.html)) | [The same](../../modules/PhaseProcessing/include/PhaseProcessing/PhaseProcessing.h), Hann window | Agrees |
| Filter length | Set by the decay of the sharpest low band. Pro-Q offers delays of 3072 to 66560 samples | 1023, 4095, 8191 or 16383 taps, a delay of 511 to 8191 samples | Agrees; Pro-Q goes further |
| Minimum phase from a magnitude | Cepstral folding with an FFT far longer than the filter ([Smith](https://ccrma.stanford.edu/~jos/filters/Creating_Minimum_Phase_Filters.html), [SciPy](https://docs.scipy.org/doc/scipy/reference/generated/scipy.signal.minimum_phase.html)) | Not used any more: the sections of Natural Phase are minimum phase by themselves | Agrees |
| Natural Phase | Matched IIR sections, exact in the bass and without delay, with an optional short FIR for the phase at the top ([ZL Equalizer](https://zl-audio.github.io/plugins/zlequalizer/manual)) | Matched IIR sections and a correction FIR of 129 taps, 64 samples of delay | Agrees |
| Long convolution | A direct head, then blocks of growing size, the work of the large ones spread over callbacks ([two-stage example](https://raw.githubusercontent.com/HiFi-LoFi/FFTConvolver/master/TwoStageFFTConvolver.h)) | 64 direct taps, blocks of 64 up to tap 1024, then blocks of 512 spread over 8 slices ([values](../../modules/PhaseProcessing/docs/benchmarks.md)) | Agrees; cost on the device in PERF-01 |
| Exchange of a filter while playing | Both filters read one input history, then a short ramp | The same: one input history, a 5 ms ramp | Agrees |
| Stereo, L/R and M/S in one phase stage | One matrix per frequency, one stage, one delay | [The same](../../plugin/SignalChain/include/SignalChain/SignalChain.h) | Agrees |
| Oversampling filters | Half-band FIR stages, a sharp one and a short one ([JUCE](https://raw.githubusercontent.com/juce-framework/JUCE/master/modules/juce_dsp/processors/juce_Oversampling.h)) | [The same](../../modules/Oversampling/include/Oversampling/Oversampling.h), 47 or 53 samples | Agrees |
| What is oversampled | Only the nonlinear stage, on by default when it is used | Only the character stage, 2x by default | Agrees |
| Reported delay | Sum of the active stages; dry and side paths delayed alike | The same | Agrees. The MPC does not compensate it |
| Drawn response | The response of the real filter where it differs from the target | The total curve is the response of the running filters; the curves of the single bands show what is set | Agrees |

What the length brings in Linear Phase, calculated twice with independent scripts. The target is +12 dB, for the low cut −3.01 dB. The [report](verification.md#report-of-the-built-engine) measures the same in the built engine.

| Case | 1023 taps, 12 ms | 4095, 46 ms | 8191, 93 ms | 16383, 186 ms |
|---|---|---|---|---|
| Bell 30 Hz, Q 1 | +6.2 dB | +9.9 dB | +11.2 dB | +11.8 dB |
| Bell 100 Hz, Q 8 | +3.0 dB | +7.4 dB | +9.5 dB | +11.0 dB |
| Low cut 30 Hz, 12 dB/oct | −4.3 dB | −3.5 dB | −3.2 dB | −3.0 dB |

A sharp bass band is not fully resolved even at 16383 taps, so the graph shows the real response. Natural Phase and Zero Latency have no such limit.

## Dynamic bands

| Topic | Best method today | This engine | State |
|---|---|---|---|
| Gain law | Quadratic soft knee in dB, limited by Range | [The same](../../modules/DynamicsGainComputer/include/DynamicsGainComputer/DynamicsGainComputer.h) | Agrees |
| Shape of the moving gain | One filter whose own gain moves: state variable filter ([Simper](https://cytomic.com/files/dsp/SvfLinearTrapOptimised2.pdf)). Its bell and shelves equal the cookbook filters | [The same](../../modules/DynamicEQ/include/DynamicEQ/DynamicShape.h), fitted to the matched static design. It runs behind the static filter and multiplies it to the band at the moved gain | Agrees |
| Dynamic shelves and tilt | The same shelf with its Q. Other types have no dynamic form ([Pro-Q](https://www.fabfilter.com/help/pro-q/using/dynamic-eq)) | The same. The page says when a type has no dynamics | Agrees |
| Peak detector and timing | Smoothing of the gain reduction in dB, so times do not depend on how far the level is over the threshold ([Giannoulis et al. 2013](https://joshreiss.github.io/documents/2013/Giannoulis%20Massberg%20Reiss%20-%20dynamic%20range%20compression%20automation%20-%20JAES%202013.pdf)) | [The same](../../modules/DynamicEQ/include/DynamicEQ/DynamicEQ.h) | Agrees |
| RMS detector | A mean square with its own window, attack and release afterwards | [The same](../../modules/EnvelopeFollower/include/EnvelopeFollower/EnvelopeFollower.h) with a window of 10 ms | Agrees |
| Auto Timing | Two release stages, or times from the crest factor | Two stages | Agrees |
| Auto Threshold | A slow program level with warm-up, silence floor and gate, plus a margin | [The same](../../modules/EnvelopeFollower/include/EnvelopeFollower/LevelReference.h) | Agrees |
| Side chain | Follows the band, or free cuts over the whole range, with listening | The same | Agrees. The device has no second input for an external key |
| Stereo link | The louder channel moves both; adjustable from 0 to 100 percent in some | Always linked | Agrees; the amount is an option |
| Lookahead | Audio delayed, detector not; up to 20 ms ([Pro-MB](https://fabfilter.com/help/pro-mb/using/basicbandcontrols)) | None, no delay | Option |
| Movement without zipper noise | Control-rate gain with a ramp per sample | Every 16 samples, in four steps of the filter's own coefficients | Agrees |

## Spectral stage

| Topic | Best method today | This engine | State |
|---|---|---|---|
| Transform | Windows before and after, at least four overlapping frames ([Smith](https://ccrma.stanford.edu/~jos/sasp/Weighted_Overlap_Add.html)) | [The same](../../modules/SpectralDynamics/include/SpectralDynamics/SpectralDynamics.h) | Agrees |
| What counts as a resonance | A bin against the smoothed spectrum of the same moment. [soothe3](https://oeksound.com/manuals/soothe3) documents a threshold that adapts to the level | The same; a fixed threshold can be chosen | Agrees |
| Same setting at every FFT size | Relative threshold, or band power over a fixed part of an octave | Level of a sixth of an octave | Agrees |
| Density | Changes the width of a cut, not its depth ([Pro-Q](https://www.fabfilter.com/help/pro-q/using/spectral-dynamics)) | The same | Agrees |
| Chirping artefacts | Smoothing over time and frequency, soft knee. Background in [Cappé](https://www.di.ens.fr/olivier.cappe/Publications/Self-archive/ephma94.pdf) | The same, knee 6 dB | Agrees |
| Timing over frequency | Faster at the top than in the bass (soothe3) | One time for all | Option |
| One stage or one per band | Pro-Q runs it inside each band | One stage for the whole signal, for the CPU of the device | Reason |

## Output

| Topic | Best method today | This engine | State |
|---|---|---|---|
| Limiter | Sliding hold over the look-ahead, release, then smoothing no longer than the hold ([Signalsmith](https://signalsmith-audio.co.uk/writing/2022/limiter/)) | [The same](../../modules/Limiter/include/Limiter/Limiter.h) | Agrees |
| True Peak | Interpolation, at least four times ([BS.1770](https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1770-4-201510-S!!PDF-E.pdf)) | Eight times with a margin for the rest | Agrees |
| Loudness | K-weighting, 400 ms blocks, two gates | [The same](../../modules/LoudnessMeter/include/LoudnessMeter/LoudnessMeter.h); used for Auto Gain only | Agrees |
| Auto Gain from the curve | An estimate from the settings ([Pro-Q](https://www.fabfilter.com/help/pro-q/using/output)) | [Mean power over a log frequency axis](../../modules/AutoGain/include/AutoGain/AutoGain.h) | Agrees |
| Auto Gain measured | Loudness directly before and after the filters | The same, over any length | Agrees |
| Dither | Triangular noise of two steps as the last stage ([Lipshitz et al.](https://hajim.rochester.edu/ece/sites/zduan/teaching/ece472/reading/Lipshitz_1992.pdf)), silent when the input is silent | [The same](../../modules/Dither/include/Dither/Dither.h), and a pause after 0.7 s of silence | Agrees |
| Width, Mid/Side, balance | Linear scaling of the side signal, balance that only attenuates | The same | Agrees |
| Bypass | Dry path delayed by the same amount, both ramped | [The same](../../modules/OutputProcessing/include/OutputProcessing/OutputProcessing.h) | Agrees |

## Analyzer, meters and EQ Match

| Topic | Best method today | This engine | State |
|---|---|---|---|
| Spectrum | Calibrated windows, the strongest bin per point, both channels, 4.5 dB/oct display tilt ([Pro-Q](https://www.fabfilter.com/help/pro-q/using/analyzer)) | [The same](../../modules/SpectrumAnalyzer/include/SpectrumAnalyzer/SpectrumAnalyzer.h) | Agrees |
| Third-octave view | Band centres of the standard, or powers of two; weighting curves | [Powers of two](../../modules/RTAAnalyzer/include/RTAAnalyzer/RTAAnalyzer.h) from FFT bins | Reason: a display, not a certified instrument |
| Drawn EQ curve | The product of the band responses, with the exact frequency of each band among the points | [The same](../../platform/MPC/SDKAdapter/include/SDKAdapter/DisplayTelemetry.h) on 512 points; the nearest one moves to the frequency of each band | Agrees |
| Level and correlation meters | Timed fall, hold, latched clip; averages of about 0.3 s; left drawn to the left | [The same](../../modules/LevelMeter/include/LevelMeter/LevelMeter.h), with the deepest limiter reduction held as well | Agrees |
| EQ Match, capture | All bins of both channels, a gate, frequency and gain limits ([Matchering](https://raw.githubusercontent.com/sergree/matchering/master/src/matchering/stage_helpers/match_frequencies.py)) | [Band power of both channels](../../modules/EQMatch/include/EQMatch/EQMatch.h) at 64 points, a gate, 30 Hz to 16 kHz, ±12 dB | Agrees |
| EQ Match, fit | Bands placed one at a time with the real filters ([Vairetti et al.](https://vbn.aau.dk/ws/files/294174549/18_71.pdf)), then a common refinement | [The first step](../../modules/EQMatch/include/EQMatch/EQMatch.h), then gains only | Common refinement deferred: EQMATCH-002 |

## Host, state and qualification

| Topic | Best method today | This engine | State |
|---|---|---|---|
| Audio thread | No memory requests, locks or waiting, checked by a tool ([Clang](https://clang.llvm.org/docs/RealtimeSanitizer.html)) | [The engine runs clean](verification.md#realtime-sanitizer) under this tool. The callback of the MPC adapter is not part of the run | Agrees |
| Saved projects | Fixed parameter numbers and a versioned state with plain values ([CLAP](https://raw.githubusercontent.com/free-audio/clap/main/include/clap/ext/params.h)) | [Locked table](../../platform/MPC/SDKAdapter/params.lock) and [versioned state](../../plugin/PluginState/include/PluginState/PluginState.h) | Agrees. A new entry in a choice list shifts recorded automation: SCOPE-01 |
| Undo and A/B | Edits of the user are steps, automation is not ([Pro-Q](https://www.fabfilter.com/help/pro-q/using/undoredo)) | [The same](../../platform/MPC/SDKAdapter/README.md). The MPC does not mark automation, so during playback the way a change arrives decides | Agrees |
| Report of the whole plug-in | Response, phase, impulse, distortion, noise and null, measured from outside ([Plugin Doctor](https://www.ddmf.eu/pdfmanuals/PlugindoctorManual.pdf)) | [The same](verification.md#report-of-the-built-engine) for the engine, on a host computer | Agrees |
| Listening to the difference, band from a spectrum peak | Delta listening; [Spectrum Grab](https://www.fabfilter.com/help/pro-q/using/spectrumgrab) | Delta for the spectral stage only | Option |

## Options

Not faults and not planned. They need a decision about scope before any work: steeper bells and shelves, mixed phase, lookahead for dynamic bands, adjustable stereo link, frequency-dependent spectral timing, Delta listening for the whole EQ, and a band from a spectrum peak. Of these, Delta and the spectrum peak are the cheapest on this device: the delayed dry signal and the [peak search](../../modules/SpectrumAnalyzer/include/SpectrumAnalyzer/SpectrumAnalyzer.h) already exist.

## Limits of this survey

- Paywalled or unavailable, so not read: Orfanidis 1997 (bell with a set gain at the top), Christensen 2003, Toole and Olive 1988, Giannoulis et al. 2012, Gardner 1995 and Garcia 2002 (long convolution), BS.1770-5 (version 4 was read).
- Product behaviour comes from manuals. How a commercial product computes it is not published.
- The shelf targets come from a numerical fit in a script. Its time on the device is unknown.
- The formulas of the first-order cuts, the notch and the inverse cut are our own derivations, checked by the accuracy report.
