# GPU component verification

The [MpcKit adapter](../../../platform/MPC/SDKAdapter/include/SDKAdapter/MpcKitAnalyzer.h) builds the graph scene from host snapshots. `describe` supplies the GPU helper and the CPU fallback uses that same scene through `renderScene`. The [pinned scene tests](../../../platform/MPC/SDKAdapter/tests/test_mpckit_analyzer.cpp) cover construction, capacity, drawing and the CPU path. The [compatibility audit](../../../platform/MPC/UI/Compatibility/README.md) records device observations.

| Catalog component | Scene data and owner |
| --- | --- |
| CurveRenderer | Shared plot coordinates and polyline/band primitives in the [curve renderer](../../../platform/MPC/UI/Components/GPU/CurveRenderer/README.md) and live pages. |
| EQCurveDisplay | EQ and Dynamic scenes use prepared filter responses, band ranges, processing telemetry and output meters from [DisplayTelemetry](../../../platform/MPC/SDKAdapter/include/SDKAdapter/DisplayTelemetry.h). |
| GoniometerDisplay | Analyzer and Stereo render channel samples in M/S coordinates with clipping to plot bounds. |
| RTADisplay | Analyzer draws integrated band levels from the frame as bars. |
| SpectralReductionDisplay | Dynamic renders actual spectral gain snapshot columns and separate configured threshold/range overlays. |
| SpectrogramDisplay | Analyzer maps buffered log-frequency spectra to time/level cells. |
| SpectrumDisplay | Analyzer and live pages draw pre/post FFT curves. Match overlays use the same plot scene. |
| StereoFrequencyDisplay | Analyzer draws separate M/S spectra from the same frame and plot scale. |
| WaterfallDisplay | Analyzer renders decimated history with age-based decay and a display-speed time axis. |
| WaveformDisplay | Analyzer draws both time-domain channels from one snapshot. |

The plots use [AnalyzerModes](../../../platform/MPC/SDKAdapter/include/SDKAdapter/AnalyzerModes.h) and [LivePageViews](../../../platform/MPC/SDKAdapter/include/SDKAdapter/LivePageViews.h). Device acceptance covers coordinate calibration, clipping, telemetry, resizing, visibility, teardown and audio stability.
