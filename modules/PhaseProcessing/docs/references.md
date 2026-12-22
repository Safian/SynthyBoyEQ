# PhaseProcessing — references

Starting reading (not a completed literature review): [technical reference](https://www.dsprelated.com/freebooks/filters/).

[FabFilter Pro-Q documentation](https://www.fabfilter.com/help/pro-q/) is a feature/workflow reference only; it does not establish proprietary algorithms. Record exact chapter, authors, version, date, relevance and license before implementation. For non-DSP modules prioritize host SDK documentation and state/UI contracts.

## Baseline algorithm reference

Julius O. Smith, *Spectral Audio Signal Processing*, [Frequency Sampling Method for FIR Filter Design](https://www.dsprelated.com/freebooks/sasp/Frequency_Sampling_Method_FIR.html). Supports the IDFT design basis; actual filter errors must be measured.

Julius O. Smith, *Spectral Audio Signal Processing*, [Minimum-Phase Filter Design](https://www.dsprelated.com/freebooks/sasp/Minimum_Phase_Filter_Design.html) and [Minimum-Phase and Causal Cepstra](https://www.dsprelated.com/freebooks/sasp/Minimum_Phase_Causal_Cepstra.html), consulted 2026-12-02. Basis for log-magnitude/phase and real-cepstrum causal reconstruction; finite truncation, floor and direct implementation are the project candidate choices.
