# Sampling decision

The [stereo convention](../../StereoProcessing/docs/references.md) fixes positive Side for a positive left-only input. Mono inputs are vertical, opposite inputs horizontal. Sampling uniformly retains endpoint timing. A peak selector could preserve an isolated spike between sampled points, but changes their time grid. This display is not a peak meter. Clamping in the sampler would prevent reconstructing over-range inputs, so only the display should clamp coordinates.
