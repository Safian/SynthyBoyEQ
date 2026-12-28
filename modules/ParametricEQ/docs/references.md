# ParametricEQ — references

Starting reading (not a completed literature review): [technical reference](https://www.dsprelated.com/freebooks/filters/).

[FabFilter Pro-Q documentation](https://www.fabfilter.com/help/pro-q/) is a feature/workflow reference only; it does not establish proprietary algorithms. Record exact chapter, authors, version, date, relevance and license before implementation. For non-DSP modules prioritize host SDK documentation and state/UI contracts.

## Coefficient changes while running

Consulted 2026-12-26. Common equalizers keep the filter state when coefficients change and clear it only when the order changes: [JUCE IIRFilter](https://raw.githubusercontent.com/juce-framework/JUCE/master/modules/juce_dsp/processors/juce_IIRFilter_Impl.h), [CamillaDSP biquad](https://raw.githubusercontent.com/HEnquist/camilladsp/master/src/filters/biquad.rs), [x42 fil4](https://raw.githubusercontent.com/x42/fil4.lv2/master/src/filters.h) and [LSP FilterBank](https://raw.githubusercontent.com/lsp-plugins/lsp-dsp-units/HEAD/src/main/filters/FilterBank.cpp). x42 and [LSP Parametric Equalizer](https://github.com/lsp-plugins/lsp-plugins-para-equalizer/blob/master/src/main/plug/para_equalizer.cpp) also interpolate, and LSP does not smooth a type change. Aaron Wishnick, [Time-Varying Filters for Musical Applications](https://www.dafx14.fau.de/papers/dafx14_aaron_wishnick_time_varying_filters_for_.pdf), DAFx-14, compares structures under modulation. The third-octave limit comes from the measurement above, not from these sources. No code was copied.
