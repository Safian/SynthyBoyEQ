# LoudnessMeter verification

The [standalone tests](../tests/test.cpp) passed in Release mode. See [measurements](benchmarks.md).

At 48 kHz feed identical 1 kHz sine samples to both channels. In four consecutive seconds set peak amplitudes 0.00001, 0.001, 0.1 and 0.005. For the same stereo f32le input [FFmpeg 9.1](https://ffmpeg.org/ffmpeg-filters.html#ebur128-1) with `-af ebur128` reported −21.1 LUFS integrated and −34.8 LUFS relative threshold. The 37-window capture must agree on integrated loudness within 0.06 LU. One-second vectors check silence, sub-gate and above-gate levels. A 19,199-frame capture has no complete window. Reset clears partial energy and all readings. The independent test executable is not linked or redistributed. No official corpus certification is implied.
