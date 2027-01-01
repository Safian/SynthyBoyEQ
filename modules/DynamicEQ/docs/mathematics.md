# Mathematical foundation

## The filter of the moving gain

Let H(g) be the matched static design of the band at gain g (Bell, Low Shelf, High Shelf, Tilt Shelf), gs the static gain and gd the signed moving gain. The stage behind H(gs) applies C(gd)=H(gs+gd)/H(gs). With H(g)=B(g)/A(g): C is H(gd) itself when gs=0, else the two sections B(gs+gd)/B(gs) and A(gs)/A(gs+gd). B(gs) is minimum phase, so both sections are stable, and both are exactly 1 at gd=0. A band of another slope is a product of such sections (Butterworth cascade), and C is the product of the same quotient for each of them; every section moves smoothly with the gain.

Each section runs as a trapezoidal state variable filter ([Simper](https://cytomic.com/files/dsp/SvfLinearTrapOptimised2.pdf)), which represents any stable biquad with g>0, k>0 and the numerator n0 s²+n1 s+n2 over s²+k s+1. It stays stable while g and k vary in any way ([Wishnick](https://dafx14.fau.de/papers/dafx14_aaron_wishnick_time_varying_filters_for_.pdf)). g, k and the numerator are interpolated, not the mix gains n0, n1−n0 k and n2−n0: near Nyquist those are large and nearly cancel. The table has a node on gs+gd=0, where the designs have a corner.

In one piece with the static band the stage runs H(gs+gd)=B(gs+gd)/A(gs+gd). Of the two sections above, A(gs) and B(gs) cancel against H(gs): the poles are those of the second section and the zeros those of the first. With corner g1 and numerator (n0,n1,n2) of the first, g2 and (m0,m1,m2) of the second, and L, U the gains of H(gs) at 0 Hz and at Nyquist, the numerator is (U n0 m0, L n1 m2 g2/g1, L n2 m2).

The static filter is a transposed direct form II, this one a state variable filter. Two filters with the same coefficients go on with the same output when both give the same next two samples for silence, which is a linear map between their two states ([StateVariable.h](../../Biquad/include/Biquad/StateVariable.h)). Where the zeros cancel the poles the states cannot be seen in the output, and they start at 0.

## Gain law and timing

The level (|x|, or the windowed RMS) goes through the [gain computer](../../DynamicsGainComputer/docs/mathematics.md); the resulting reduction r, 0 to |Range|, is smoothed in dB with the branching attack/release recurrence (Giannoulis, Massberg and Reiss 2012, 2013), so the times do not depend on how far the level is over the threshold. In ExpandBelow Attack remains the reaction to a rising level: the recurrence acts on |Range|−r, so the short dips of a waveform do not count as a fallen level. gd is the result with the sign of the Range; below 1e-6 dB it is 0.

Complementary routing is delegated to [StereoProcessing](../../StereoProcessing/README.md), detector filters and level to [SidechainDetector](../../SidechainDetector/README.md). Fast changes of a high-Q filter ring, as any resonance does when its gain jumps.

## Automatic threshold reference

The control rate is Fs/P, where P is the update period. Use the program reference from [EnvelopeFollower](../../EnvelopeFollower/docs/mathematics.md#program-reference). It waits settleMs+settleFactor·(attack+W+T), where W is the RMS window (0 for Peak) and T is the time constant of the linked band filter: Q/(πf) for Bell and 1/(2πf) for a shelf. Before that the detector level is still rising and would give a reference far below the signal. For an initialized reference r, the effective threshold is clamp(r+m) for compression above or clamp(r−m) for expansion below. Margin, tracking time, silence floor, gate, hold and settling belong to the [canonical contract](../parameters.json); clamp bounds belong to [DynamicsGainComputer](../../DynamicsGainComputer/README.md). Feed the result to the existing gain law; there is no correction until the reference is initialized. This is a causal slow baseline-relative detector, not percentile-based automatic thresholding.

During a live configuration transition, use the [parallel crossfade](../../ParametricEQ/docs/mathematics.md#transition-baseline) between the previous and newly prepared dynamic stage on the same slot input. Both start from the same detector level and gain and then run independently.
