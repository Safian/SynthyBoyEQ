# Balance decision

Use the [one-sided attenuation convention](../../StereoProcessing/docs/references.md). The three gain anchors are (1,0), (1,1) and (0,1). Linear interpolation leaves the nearer channel unchanged. An equal-power mono pan would attenuate each channel by about 3.01 dB at center and thus fail stereo identity. No crossfeed, gain boost or additional DSP dependency is needed.
