# Algorithm candidates

The first baseline added a fixed band pass in parallel. It did not cancel an opposite static gain and had another shape than the band, so it was replaced by one filter whose own gain moves (C(gd)=H(gs+gd)/H(gs)). Redesigning on the audio thread is too expensive and the matched shelves have no closed form, hence a table of designs read in state variable form. Measured limits: [verification](verification.md). Per-band spectral processing remains another candidate. This is not a commercial EQ algorithm claim or a production optimum. [References](references.md).

The initial automatic-threshold candidate is a dB-domain exponential reference, selected for bounded constant memory and existing control-rate integration. Compare to running quantiles, dual-time-constant estimators and robust gated statistics on transient and sustained sources. No measured comparative optimality.

The −70 dB floor and the 20 dB relative gate are the values with which [libebur128](https://raw.githubusercontent.com/jiixyj/libebur128/master/ebur128/ebur128.c) gates loudness range, and the hold is its three-second short-term window. The [ZL Equalizer 2 manual](https://zl-audio.github.io/plugins/zlequalizer2/manual) describes a learned threshold that ignores silence. The settling time and the cumulative start are choices of this project.
