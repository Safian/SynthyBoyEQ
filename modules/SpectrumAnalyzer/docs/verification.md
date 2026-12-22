# Verification

[Executable test](../tests/test.cpp) checks coherent amplitude and Parseval-normalized energy for each window, local peak interpolation, smoothing/freeze/hold, and streaming overlap/gap behavior. Full dynamic range, leakage, noise density, source routing, performance and MPC visualization tests remain open.

Collision checks cover matched and unmatched bins, DC and silence exclusion, invalid input leaving flags unchanged and negative tolerance rejection.

An independent direct DFT checks every one-sided bin for coherent amplitude and mean-square normalization under rectangular, Hann, Hamming and Blackman windows. The fixture combines a noncoherent strong tone, a second tone more than 70 dB lower and deterministic weak noise. DC and Nyquist are included. A separate smoothing oracle checks that one time constant reduces the internally smoothed power by exactly 1/e. Existing stream tests exercise overlap and sample gaps. MPC latency alignment and delivery scheduling still need end-to-end checks.
