# Mathematics

Estimated mode assumes equal uncorrelated input-channel power and uniform power per octave: for transfer matrix H, output/input power ratio at a frequency is tr(H H*)/2. Average over log-frequency midpoints and compensate by −10 log10(mean ratio). Measured mode subtracts post-capture integrated loudness from pre-capture integrated loudness; loudness and gates belong to [LoudnessMeter](../../LoudnessMeter/docs/mathematics.md). Clamp both estimates by the canonical [compensation domain](../parameters.json). These are different estimators, not equivalent for arbitrary content.
