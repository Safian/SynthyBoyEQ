# FractionalSlope — benchmarks

Compare candidate performance with identical input, compiler flags and accuracy targets. Record measured CPU cost separately from host response characterization.

## Realized stopped FIR cuts on the host

The [impulse renderer](../benchmarks/fir/render.cpp) runs the production EQEngine at a 4 kHz cutoff using 9 or 63 dB/oct fractional slope, or Brickwall. It measures both cut directions at 44.1, 48 and 96 kHz and at all four MPC quality settings (255, 511, 1023 and 2047 taps). The renderer checks the exact reported delay of 127, 255, 511 or 1023 samples, respectively. All 72 configurations produced finite impulses with the expected support. Measured on 2026-12-27 with the analog cut targets. A 9 dB/oct High Cut at 4 kHz falls to 0.1 only near 20 kHz, hence its wide transition.

The [runner](../benchmarks/fir/measure.py) analyzes the impulse on a 131072-point zero-padded FFT grid. Transition width is the distance between the first 0.9 and 0.1 absolute gain crossings, walking from pass band to stop band, with interpolation between frequency bins. Pre-center energy is the percentage of total impulse energy before the reported latency sample. Pre-center peak is relative to the center coefficient. Stop-band peak is the highest response at or below 2 kHz for Low Cut and at or above 8 kHz for High Cut. These are measurement definitions for the fixture.

| Mode | Direction | Transition width (Hz) | Pre-center energy (%) | Pre-center peak (dB rel. center) | Stop-band peak (dB) |
| --- | --- | ---: | ---: | ---: | ---: |
| 9 dB/oct | High Cut | 16037.44 to 16058.46 | 20.99 to 32.86 | −5.37 to −3.02 | −9.54 to −9.53 |
| 9 dB/oct | Low Cut | 5621.36 to 5657.34 | 2.09 to 4.43 | −22.64 to −16.08 | −9.54 to −9.54 |
| 63 dB/oct | High Cut | 1245.97 to 1438.71 | 39.50 to 45.19 | −0.58 to −0.12 | −63.22 to −62.65 |
| 63 dB/oct | Low Cut | 1072.84 to 1284.65 | 3.63 to 7.99 | −21.48 to −14.15 | −63.20 to −56.98 |
| Brickwall | High Cut | 41.62 to 727.00 | 40.78 to 45.81 | −0.48 to −0.10 | −139.07 to −88.20 |
| Brickwall | Low Cut | 41.62 to 727.00 | 4.01 to 9.06 | −20.94 to −13.56 | −132.07 to −72.80 |

At 48 kHz, the Brickwall transition was 363.50, 181.22, 90.61 and 45.31 Hz for the four quality settings. The pre-center measurements characterize linear-phase impulse energy and amplitude. Audibility, release tolerances, device delay handling and actual callback cost still require separate acceptance.

On a little-endian host with NumPy installed, run from the project root:

```sh
cmake -S modules/FractionalSlope/benchmarks/fir -B /tmp/FractionalCutFIR -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/FractionalCutFIR --target render_cut_impulse
python3 modules/FractionalSlope/benchmarks/fir/measure.py /tmp/FractionalCutFIR/render_cut_impulse
```
