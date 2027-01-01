# ParameterSmoother — mathematics

A move from a to b over N samples is y_k = a + (b−a) s(k/N), k = 1…N, with

s(t) = 6t⁵ − 15t⁴ + 10t³.

s has zero slope and zero curvature at both ends and s(t) + s(1−t) = 1, so a crossfade of two equal paths is the path itself. The last sample is exactly b. The largest slope is 15/8 of a straight line's.

A straight line has a corner at each end. On a low tone the corner is a broadband click: its spectrum falls by 12 dB per octave, that of s by 24 dB. [Measured](verification.md).

A target that arrives during a move waits until the move has ended, and only the newest one counts. Turning round in the middle of a move would be a corner again. A value therefore answers after at most 2N samples.
