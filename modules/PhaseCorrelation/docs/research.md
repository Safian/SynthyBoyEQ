# Reference comparison

Compare the normalized dot product with [one minus cosine distance](https://docs.scipy.org/doc/scipy/reference/generated/scipy.spatial.distance.cosine.html). Over three whole periods, orthogonality leaves cos(phase) independent of channel gains. The test uses gains 0.75 and 0.01, windows 64, 128, 512 and 2048 and phase steps of 15° from −180° to 180°. Peak absolute error 2.63e-9 or less against 1e-7 tolerance. Silence and invalid values return no reading. There is no independent smoothing parameter. Subtracting the mean would change the intended response to DC.
