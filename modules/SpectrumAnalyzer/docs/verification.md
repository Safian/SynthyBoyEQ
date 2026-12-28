# Verification

[Executable test](../tests/test.cpp) checks coherent amplitude and Parseval-normalized energy for each window, local peak interpolation, smoothing/freeze/hold, and streaming overlap/gap behavior. Full dynamic range, leakage, noise density, source routing, performance and MPC visualization tests remain open.

The paired transform is compared bin by bin with two single transforms (within 1e-11). The ownership of bins by display points is checked for 64, 256 and 1024 points. [Scene tests](../../../platform/MPC/SDKAdapter/tests/test_analyzer_scene.cpp) put a tone near 10 kHz into the right channel only, at FFT sizes 2048 and 8192: the drawn curve, the history row and the RTA band show its level within 0.01 dB.

Collision checks cover matched and unmatched bins, DC and silence exclusion, invalid input leaving flags unchanged and negative tolerance rejection.

An independent direct DFT checks every one-sided bin for coherent amplitude and mean-square normalization under rectangular, Hann, Hamming and Blackman windows. The fixture combines a noncoherent strong tone, a second tone more than 70 dB lower and deterministic weak noise. DC and Nyquist are included. A separate smoothing oracle checks that one time constant reduces the internally smoothed power by exactly 1/e. Existing stream tests exercise overlap and sample gaps. MPC latency alignment and delivery scheduling still need end-to-end checks.
