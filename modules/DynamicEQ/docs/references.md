# DynamicEQ references

- [Andrew Simper, SvfLinearTrapOptimised2 (Cytomic, 2013)](https://cytomic.com/files/dsp/SvfLinearTrapOptimised2.pdf): the running filter. [Aaron Wishnick, Time-Varying Filters for Musical Applications (DAFx 2014)](https://dafx14.fau.de/papers/dafx14_aaron_wishnick_time_varying_filters_for_.pdf): its stability under modulation.
- [Robert Bristow-Johnson, Audio EQ Cookbook, W3C Working Group Note (2021)](https://www.w3.org/TR/audio-eq-cookbook/). The linked Bell detector is its bilinear band pass, so the check evaluates the unity-peak analog magnitude after frequency prewarping. The detector cuts are [matched sections](../../Biquad/docs/mathematics.md#matched-design).
- [Giannoulis, Massberg and Reiss, Digital Dynamic Range Compressor Design, JAES 60 (2012)](https://web.archive.org/web/20190919091940/https://www.eecs.qmul.ac.uk/~josh/documents/2012/GiannoulisMassbergReiss-dynamicrangecompression-JAES2012.pdf). Detector and control-path context. The branching smoothing in dB follows it and its 2013 revision; the handling of ExpandBelow, the timing adaptation and the threshold margin here are project choices.

The comparisons use mathematical references only. No external implementation or assets were imported.

- Detector state across parameter changes, consulted 2026-12-26: [JUCE Compressor](https://raw.githubusercontent.com/juce-framework/JUCE/master/modules/juce_dsp/widgets/juce_Compressor.cpp), [LSP Compressor](https://raw.githubusercontent.com/lsp-plugins/lsp-dsp-units/HEAD/src/main/dynamics/Compressor.cpp), [Calf](https://raw.githubusercontent.com/calf-studio-gear/calf/HEAD/src/modules_comp.cpp) and [x42 darc](https://raw.githubusercontent.com/x42/darc.lv2/HEAD/src/lv2.c) keep the envelope when threshold, ratio, knee or timing change.
