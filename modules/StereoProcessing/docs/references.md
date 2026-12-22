# Stereo transform sources

Krzysztof Foltman, Markus Schmidt and Thor Harald Johansen, [FFmpeg 8.1, libavfilter/af_stereotools.c](https://www.ffmpeg.org/doxygen/8.1/af__stereotools_8c_source.html), accessed 2026-12-20. The input balance calculation at lines 196–197 uses one-sided attenuation. Lines 257–260 implement half-sum and half-difference encoding with independently weighted reconstruction. The source is LGPL-2.1-or-later. This is a mathematical cross-check only. No FFmpeg code or runtime dependency is used by these modules.

The local [routing convention](mathematics.md) fixes the sign of Side and the normalization. Display clipping belongs to the renderer. The tests use separately derived matrix and inverse relations, independent of the production transform.
