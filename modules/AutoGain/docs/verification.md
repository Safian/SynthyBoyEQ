# AutoGain verification

The [standalone tests](../tests/test.cpp) passed in Release mode. See [measurements](benchmarks.md).

Use the four-second vectors in the test at 48 kHz dual mono. The independent [FFmpeg 9.1](https://ffmpeg.org/ffmpeg-filters.html#ebur128-1) reference reads those samples as stereo f32le. Compare `-af ebur128` to `-af equalizer=f=1000:t=q:w=1:g=6,ebur128`. The 1 kHz sine changes from −20.0 to −14.0 LUFS. The synthesized 174 BPM arpeggio and bass change from −21.1 to −20.9 LUFS. Allow 0.11 dB for the difference between two rounded readings on the musical fixture and 0.01 dB for the center sine. Silence and a −100 dBFS sine must yield no compensation.

The independent static estimate uses 16,384 log midpoints over 20 Hz to 20 kHz. Set u to f/1000, A to 10^0.15 and average ((1−u²)²+(Au)²)/((1−u²)²+(u/A)²). The negative power level is −1.444558 dB for the analog bell, within 1e-3 dB of the 512-point estimate of the running section. The estimate predicts spectral power under an equal-octave prior. Measured compensation reflects actual program energy.

Short, invalid and reset captures return no result. A copied capture retains the completed measurement. A separate 48 kHz host probe round-tripped PluginConfig.output.autoGainDb at −18, −6, −0.2, 0, 6 and 18 through encodePluginState and decodePluginState exactly. Device automation recall is outside this test.
