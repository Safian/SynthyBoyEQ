# EnvelopeFollower research

[Giannoulis, Massberg and Reiss, Digital Dynamic Range Compressor Design, JAES 60 (2012)](https://web.archive.org/web/20190919091940/https://www.eecs.qmul.ac.uk/~josh/documents/2012/GiannoulisMassbergReiss-dynamicrangecompression-JAES2012.pdf) distinguishes detector topologies and smoothing constants. The implementation uses one time constant per 1/e residual, applied to energy for RMS. A rectangular window would give different decay and memory requirements. The adaptive factors are local design choices. Keep them optional because a step test cannot establish perceptual superiority.

The sources inform the analysis. No external implementation or assets were imported. See the [verification](verification.md) and [native measurements](benchmarks.md).
