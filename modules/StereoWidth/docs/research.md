# Width decision

The [reference convention](../../StereoProcessing/docs/references.md) gives an equivalent direct matrix. With M gain g and effective Side gain h, the diagonal is (g+h)/2 and crossfeed is (g−h)/2. The test compares this matrix with the public StereoProcessing transform at every integer width. Retain the shared transform. Normalizing output power would change the mono sum. With full-scale opposite inputs, 200% width and +30 dB Side, peak output reaches about 63.25. Output gain management is a separate stage.
