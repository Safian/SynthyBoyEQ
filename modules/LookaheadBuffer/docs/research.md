# LookaheadBuffer research

[Julius O. Smith III, Physical Audio Signal Processing, A Software Delay Line](https://dsprelated.com/freebooks/pasp/Software_Delay_Line.html) describes circular storage. Retain the read-before-write ring over a shifting array. One sample update uses a fixed number of operations regardless of delay. A power-of-two mask would require rounding capacity or separate tap logic for arbitrary delays.

The sources inform the analysis. No external implementation or assets were imported. See the [verification](verification.md) and [native measurements](benchmarks.md).
