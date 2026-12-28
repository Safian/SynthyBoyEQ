# Research

Compare lookahead envelopes; measure overshoot, distortion, latency and linking.

## Smoothed lookahead gain

The gain path follows two articles by Geraint Luff (Signalsmith Audio):

- [Designing a straightforward limiter](https://signalsmith-audio.co.uk/writing/2022/limiter/): peak hold, then release, then a finite smoothing filter no longer than the hold, applied to the delayed input. The release comes before the smoothing so that its corners are smoothed too.
- [Cascaded box-filter smoothing](https://signalsmith-audio.co.uk/writing/2022/cascaded-box-filter-smoothing/): the length ratios of the three averages.

The replacement of each running sum at its wrap follows [Fast and accurate box sums](https://signalsmith-audio.co.uk/writing/2021/box-sum-cumulative/) by the same author. Only the described method is used; the code is written for this module. No comparison with other smoothing kernels has been measured.

## True-peak detection

The detector takes the magnitude of every interpolated sample and then the maximum, like the true-peak meter of [libebur128](https://raw.githubusercontent.com/jiixyj/libebur128/master/ebur128/ebur128.c) and the limiter of [x42 dpl.lv2](https://raw.githubusercontent.com/x42/dpl.lv2/master/src/peaklim.cc). Only the method is used; the code and the filter are this module's own. The eight-sample minimum attack and the 0.2 dB margin are choices of this project derived from the measurements in [verification](verification.md). They are not taken from a source.

Until 2026-12-27 the detector summed absolute contributions, a bound that holds under any gain change but turned down low frequencies up to 7.7 dB below the threshold. See [mathematics](mathematics.md).
