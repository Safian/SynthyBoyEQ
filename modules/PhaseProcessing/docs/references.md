# PhaseProcessing — references

Starting reading (not a completed literature review): [technical reference](https://www.dsprelated.com/freebooks/filters/).

[FabFilter Pro-Q documentation](https://www.fabfilter.com/help/pro-q/) is a feature/workflow reference only; it does not establish proprietary algorithms. Record exact chapter, authors, version, date, relevance and license before implementation. For non-DSP modules prioritize host SDK documentation and state/UI contracts.

## Long convolution

William G. Gardner, "Efficient convolution without input-output delay", JAES 43(3), 1995, is the established scheme of a direct head and partitions of growing size; not read for this module (paywalled). The two-stage realisation follows the published source of [TwoStageFFTConvolver](https://raw.githubusercontent.com/HiFi-LoFi/FFTConvolver/master/TwoStageFFTConvolver.h) (HiFi-LoFi, MIT), where the large tail block is computed during the following block. No code was copied. Overlap-save: Julius O. Smith, [Overlap-Save Method](https://www.dsprelated.com/freebooks/sasp/Overlap_Save_Method.html).

## Baseline algorithm reference

Julius O. Smith, *Spectral Audio Signal Processing*, [Frequency Sampling Method for FIR Filter Design](https://www.dsprelated.com/freebooks/sasp/Frequency_Sampling_Method_FIR.html). Supports the IDFT design basis; actual filter errors must be measured.

Julius O. Smith, [Window Method for FIR Filter Design](https://www.dsprelated.com/freebooks/sasp/Window_Method_FIR_Filter.html). Basis of the delayed window design.
