# DynamicsGainComputer research

[Giannoulis, Massberg and Reiss, Digital Dynamic Range Compressor Design, JAES 60 (2012)](https://web.archive.org/web/20190919091940/https://www.eecs.qmul.ac.uk/~josh/documents/2012/GiannoulisMassbergReiss-dynamicrangecompression-JAES2012.pdf) describes dB transfer curves and quadratic knees. We extend the positive-part law to a reflected downward expander with a signed EQ range. The hard knee has a slope discontinuity for non-unity ratios. Keep the existing selectable quadratic transition for continuous first derivative before the cap. A cubic extra shape control lacks a specified target.

The sources inform the analysis. No external implementation or assets were imported. See the [verification](verification.md) and [native measurements](benchmarks.md).
