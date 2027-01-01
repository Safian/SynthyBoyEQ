# ParametricEQ — baseline mathematics

Each slot cascades its scalar sections. In mixed placement, compute ordered products of 2x2 complex transfer matrices in the L/R basis. Mid placement gives diagonal (H+1)/2 and cross terms (H−1)/2; Side changes cross signs.

## Transition baseline

A near edit keeps the two states of every section and uses c_k = c_old + s(k/N)(c_new−c_old), k = 1…N, with the [fade shape](../../ParameterSmoother/docs/mathematics.md) s, for all five coefficients. The stable region of (a1, a2) is a triangle and therefore convex, so each intermediate set is stable on its own. That does not bound the transient of a changing filter: the direct-form state is scaled by the poles, and a history from a distant frequency overshoots by up to 54 dB in the [measured edits](verification.md#edit-transitions). Beyond a third of an octave, for a Flat Tilt that changes by more than 2 dB/oct, and for another type, placement or order, the slot crossfades instead.

For sample k of N of a crossfade, y = (1−s(k/N))y_old + s(k/N)y_new, k = 1…N, with the same s. Each branch has independent filter state and identical slot input. This avoids abrupt coefficient/state substitution at full amplitude, not all phase cancellation or transient artifacts. The target response remains the ordered product above.

## Static scale and analog target

If S is the normalized percent scale from the [contract](../parameters.json), use G_design = S G_raw and T_design = S T_raw for the applicable gain/tilt shapes respectively. Recompute the coefficients from the scaled design parameter; do not scale the audio samples or multiply the old complex transfer by S.

The phase modes are built from the analog magnitude of each band in real frequency, up to Nyquist. The running sections approximate the same curve, so all modes agree within the [accuracy of the sections](../../../docs/engineering/eq-reference.md#measured-filter-accuracy). The FIR realization is delegated to [PhaseProcessing](../../PhaseProcessing/README.md).
