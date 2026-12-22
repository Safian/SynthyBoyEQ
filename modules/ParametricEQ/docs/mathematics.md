# ParametricEQ — baseline mathematics

Each slot cascades its scalar sections. In mixed placement, compute ordered products of 2x2 complex transfer matrices in the L/R basis. Mid placement gives diagonal (H+1)/2 and cross terms (H−1)/2; Side changes cross signs.

## Transition baseline

For sample k of N, y = (1−k/N)y_old + (k/N)y_new, k = 1…N. Each branch has independent filter state and identical slot input. This avoids abrupt coefficient/state substitution at full amplitude, not all phase cancellation or transient artifacts. The target response remains the ordered product above.

## Static scale and analog-frequency target

If S is the normalized percent scale from the [contract](../parameters.json), use G_design = S G_raw and T_design = S T_raw for the applicable gain/tilt shapes respectively. Recompute the coefficients from the scaled design parameter; do not scale the audio samples or multiply the old complex transfer by S.

For analog-inspired phase design, each prewarped digital prototype associated with cutoff or center f_c is evaluated at digital angle θ = 2 atan((f/f_c) tan(π f_c/Fs)). This inverts the prototype's bilinear frequency warping relative to its own pivot. For common-stereo cascades multiply the individual magnitudes at their respective θ values. The finite causal phase realization is delegated to [PhaseProcessing](../../PhaseProcessing/README.md). This target is an engineering candidate, not an exact analog model for every compound shape.
