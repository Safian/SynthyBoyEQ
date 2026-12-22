# SynthyBoyEQ — User Manual

This manual describes the development build. The screen images show the Studio skin with the GPU overlay on MPC XL and MPC Key 61. See the [host validation](docs/engineering/host-validation.md) for software test coverage.

## Getting started

Open SynthyBoyEQ as an insert effect on a track. Select EQ and add or select a band. Use Dynamic for level-dependent editing, Analyzer to inspect the signal, Stereo to adjust routing, and Output to compare levels and processing.

## Installation and removal

The 0.2.7 validation builds were exercised on MPC XL (64-bit ARM) and MPC Key 61 (32-bit ARM), both on MPC OS 3.11.0.12. [Compatibility evidence](platform/MPC/UI/Compatibility/README.md)

1. Back up the project before adding the effect.
2. Close the project and stop the MPC application before installing the plug-in files. Extract the package for your MPC into the drive's `VST2 Plugins` folder, keeping the complete plug-in folder together.
3. Enable external plug-ins in the MPC preferences if needed. Restart the MPC application and open a project copy. Add SynthyBoyEQ as a track insert and check that its five tabs open.
4. To remove the effect, close the project and stop the MPC application. Remove the complete SynthyBoyEQ plug-in folder, then restart the application. To reopen the project with the effect, reinstall the same build before opening a project copy.

### Troubleshooting

- If the native EQ controls appear without a graph on Key 61, a full device restart restored the graph in the documented case. The trigger remains under investigation.
- Press STOP to apply structural changes such as phase mode or spectral FFT size. Check the applied settings and latency readouts before resuming playback.
- The MPC effect has one stereo input pair and no external sidechain input. Dynamic EQ uses internal detection.

## EQ

| MPC XL | MPC Key 61 |
|---|---|
| ![EQ on MPC XL](platform/MPC/UI/Screens/EQPage/xl-eq.png) | ![EQ on MPC Key 61](platform/MPC/UI/Screens/EQPage/k61-eq.png) |

Select or add a band, choose its filter shape and adjust it; use graph and contextual settings to inspect the result.

[Screen documentation](platform/MPC/UI/Screens/EQPage/README.md) · [Revised concept](platform/MPC/UI/Screens/EQPage/references/revised.png) · [Control bindings](platform/MPC/UI/Screens/EQPage/bindings.md)

### Related modules

- [ParametricEQ](modules/ParametricEQ/README.md)
- [FractionalSlope](modules/FractionalSlope/README.md)
- [StereoProcessing](modules/StereoProcessing/README.md)
- [Interaction](modules/Interaction/README.md)
- [PresetsAutomation](modules/PresetsAutomation/README.md)
- [BellFilter](modules/BellFilter/README.md)
- [LowShelfFilter](modules/LowShelfFilter/README.md)
- [HighShelfFilter](modules/HighShelfFilter/README.md)
- [LowCutFilter](modules/LowCutFilter/README.md)
- [HighCutFilter](modules/HighCutFilter/README.md)
- [NotchFilter](modules/NotchFilter/README.md)
- [BandPassFilter](modules/BandPassFilter/README.md)
- [TiltShelfFilter](modules/TiltShelfFilter/README.md)
- [FlatTiltFilter](modules/FlatTiltFilter/README.md)
- [AllPassFilter](modules/AllPassFilter/README.md)
- [SpectrumAnalyzer](modules/SpectrumAnalyzer/README.md)
- [LevelMeter](modules/LevelMeter/README.md)

## Dynamic

| MPC XL | MPC Key 61 |
|---|---|
| ![Dynamic on MPC XL](platform/MPC/UI/Screens/DynamicPage/xl-dynamic.png) | ![Dynamic on MPC Key 61](platform/MPC/UI/Screens/DynamicPage/k61-dynamic.png) |

Select a band, switch between dynamic and spectral editing, and access advanced and sidechain settings when needed.

[Screen documentation](platform/MPC/UI/Screens/DynamicPage/README.md) · [Revised concept](platform/MPC/UI/Screens/DynamicPage/references/revised.png) · [Control bindings](platform/MPC/UI/Screens/DynamicPage/bindings.md)

### Related modules

- [DynamicEQ](modules/DynamicEQ/README.md)
- [DynamicsGainComputer](modules/DynamicsGainComputer/README.md)
- [EnvelopeFollower](modules/EnvelopeFollower/README.md)
- [SidechainDetector](modules/SidechainDetector/README.md)
- [SpectralDynamics](modules/SpectralDynamics/README.md)
- [LevelMeter](modules/LevelMeter/README.md)
- [SpectrumAnalyzer](modules/SpectrumAnalyzer/README.md)

## Analyzer

| MPC XL | MPC Key 61 |
|---|---|
| ![Analyzer on MPC XL](platform/MPC/UI/Screens/AnalyzerPage/xl-analyzer.png) | ![Analyzer on MPC Key 61](platform/MPC/UI/Screens/AnalyzerPage/k61-analyzer.png) |

Choose the analysis view and signal source. Inspect the plot, capture a Match reference and compare traces within the same instance.

| Analyzer mode | MPC XL | MPC Key 61 |
|---|---|---|
| RTA | ![RTA on MPC XL](platform/MPC/UI/Screens/AnalyzerPage/xl-analyzer-rta.png) | ![RTA on MPC Key 61](platform/MPC/UI/Screens/AnalyzerPage/k61-analyzer-rta.png) |
| Spectrogram | ![Spectrogram on MPC XL](platform/MPC/UI/Screens/AnalyzerPage/xl-analyzer-spectrogram.png) | ![Spectrogram on MPC Key 61](platform/MPC/UI/Screens/AnalyzerPage/k61-analyzer-spectrogram.png) |
| Waterfall | ![Waterfall on MPC XL](platform/MPC/UI/Screens/AnalyzerPage/xl-analyzer-waterfall.png) | ![Waterfall on MPC Key 61](platform/MPC/UI/Screens/AnalyzerPage/k61-analyzer-waterfall.png) |
| Goniometer | ![Goniometer on MPC XL](platform/MPC/UI/Screens/AnalyzerPage/xl-analyzer-goniometer.png) | ![Goniometer on MPC Key 61](platform/MPC/UI/Screens/AnalyzerPage/k61-analyzer-goniometer.png) |
| Stereo Frequency | ![Stereo Frequency on MPC XL](platform/MPC/UI/Screens/AnalyzerPage/xl-analyzer-stereo-frequency.png) | ![Stereo Frequency on MPC Key 61](platform/MPC/UI/Screens/AnalyzerPage/k61-analyzer-stereo-frequency.png) |
| Waveform | ![Waveform on MPC XL](platform/MPC/UI/Screens/AnalyzerPage/xl-analyzer-waveform.png) | ![Waveform on MPC Key 61](platform/MPC/UI/Screens/AnalyzerPage/k61-analyzer-waveform.png) |

[Screen documentation](platform/MPC/UI/Screens/AnalyzerPage/README.md) · [Revised concept](platform/MPC/UI/Screens/AnalyzerPage/references/revised.png) · [Control bindings](platform/MPC/UI/Screens/AnalyzerPage/bindings.md)

### Related modules

- [SpectrumAnalyzer](modules/SpectrumAnalyzer/README.md)
- [RTAAnalyzer](modules/RTAAnalyzer/README.md)
- [SpectrogramAnalyzer](modules/SpectrogramAnalyzer/README.md)
- [WaterfallAnalyzer](modules/WaterfallAnalyzer/README.md)
- [StereoAnalyzer](modules/StereoAnalyzer/README.md)
- [EQMatch](modules/EQMatch/README.md)
- [InstanceManagement](modules/InstanceManagement/README.md)
- [Interaction](modules/Interaction/README.md)
- [FFT](modules/FFT/README.md)
- [PhaseCorrelation](modules/PhaseCorrelation/README.md)
- [Goniometer](modules/Goniometer/README.md)
- [LevelMeter](modules/LevelMeter/README.md)

## Stereo

| MPC XL | MPC Key 61 |
|---|---|
| ![Stereo on MPC XL](platform/MPC/UI/Screens/StereoPage/xl-stereo.png) | ![Stereo on MPC Key 61](platform/MPC/UI/Screens/StereoPage/k61-stereo.png) |

Choose global or per-band view; inspect channel data, adjust width or routing, and monitor the result.

[Screen documentation](platform/MPC/UI/Screens/StereoPage/README.md) · [Revised concept](platform/MPC/UI/Screens/StereoPage/references/revised.png) · [Control bindings](platform/MPC/UI/Screens/StereoPage/bindings.md)

### Related modules

- [StereoWidth](modules/StereoWidth/README.md)
- [StereoBalance](modules/StereoBalance/README.md)
- [StereoProcessing](modules/StereoProcessing/README.md)
- [StereoAnalyzer](modules/StereoAnalyzer/README.md)
- [PhaseCorrelation](modules/PhaseCorrelation/README.md)
- [Goniometer](modules/Goniometer/README.md)
- [LevelMeter](modules/LevelMeter/README.md)

## Output

| MPC XL | MPC Key 61 |
|---|---|
| ![Output on MPC XL](platform/MPC/UI/Screens/OutputPage/xl-output.png) | ![Output on MPC Key 61](platform/MPC/UI/Screens/OutputPage/k61-output.png) |

Compare input and output levels, adjust gain, and open contextual processing, limiter or utility controls as needed. Independent measurements verified the −6 dBTP True Peak ceiling at 44.1, 48 and 96 kHz with dither off and with 16-bit and 24-bit dither. [Limiter verification](modules/Limiter/docs/verification.md#independent-post-dither-true-peak-check)

[Screen documentation](platform/MPC/UI/Screens/OutputPage/README.md) · [Revised concept](platform/MPC/UI/Screens/OutputPage/references/revised.png) · [Control bindings](platform/MPC/UI/Screens/OutputPage/bindings.md)

### Related modules

- [OutputProcessing](modules/OutputProcessing/README.md)
- [ParametricEQ](modules/ParametricEQ/README.md)
- [AutoGain](modules/AutoGain/README.md)
- [Limiter](modules/Limiter/README.md)
- [PhaseProcessing](modules/PhaseProcessing/README.md)
- [CharacterProcessing](modules/CharacterProcessing/README.md)
- [Oversampling](modules/Oversampling/README.md)
- [Dither](modules/Dither/README.md)
- [LevelMeter](modules/LevelMeter/README.md)
- [SpectrumAnalyzer](modules/SpectrumAnalyzer/README.md)
- [LoudnessMeter](modules/LoudnessMeter/README.md)
- [LookaheadBuffer](modules/LookaheadBuffer/README.md)

## Internal DSP and shared infrastructure

[All module documentation](modules/README.md) · [Plugin components](plugin/README.md) · [MPC UI](platform/MPC/UI/README.md)

For host processing, analyzer transport and managed preset APIs, see [EQEngine](plugin/EQEngine/README.md), [SignalChain](plugin/SignalChain/README.md), [PluginState](plugin/PluginState/README.md) and [PresetManager](plugin/PresetManager/README.md).

## Host development workflow

The [PresetManager](plugin/PresetManager/README.md) is the authoritative control-side entry point for audition, live editing and compatible preset recall. The [EQEngine](plugin/EQEngine/README.md) owns analysis scheduling and aligned comparisons. See [EQMatch](modules/EQMatch/README.md) for file reference capture. These are host development APIs, not released MPC controls.

For the current host development contracts, see [automation and analyzer transport](plugin/EQEngine/docs/implementation.md), [live preset and latency negotiation](plugin/PresetManager/docs/implementation.md), and [offline reference import](modules/EQMatch/docs/implementation.md). The host adapter must expose and verify these before they are presented as MPC features.
