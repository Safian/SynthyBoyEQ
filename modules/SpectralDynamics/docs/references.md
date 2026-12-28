# SpectralDynamics — references

Starting reading (not a completed literature review): [technical reference](https://www.dsprelated.com/freebooks/sasp/).

[FabFilter Pro-Q documentation](https://www.fabfilter.com/help/pro-q/) is a feature/workflow reference only; it does not establish proprietary algorithms. Record exact chapter, authors, version, date, relevance and license before implementation. For non-DSP modules prioritize host SDK documentation and state/UI contracts.

## Baseline algorithm reference

Overlap and transform settings compared with [NIH-plug Spectral Compressor](https://github.com/robbert-vdh/nih-plug/blob/master/plugins/spectral_compressor/src/lib.rs) and [libspecbleach](https://github.com/lucianodato/libspecbleach/blob/main/src/shared/configurations.h); threshold that adapts to the level: [soothe3 manual](https://oeksound.com/manuals/soothe3); spectral mode behaviour: [Pro-Q spectral dynamics](https://www.fabfilter.com/help/pro-q/using/spectral-dynamics). The same-frame neighbourhood that leaves out the measured band follows cell-averaging detection with guard cells.

Julius O. Smith, *Spectral Audio Signal Processing*, [Weighted Overlap Add](https://www.dsprelated.com/freebooks/sasp/Weighted_Overlap_Add.html). Supports squared-window overlap normalization and root-Hann construction.
