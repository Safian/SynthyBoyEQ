# FractionalSlope — benchmarks

Compare candidate performance with identical input, compiler flags and accuracy targets. Record measured CPU cost separately from host response characterization.

## Realized stopped FIR cuts on the host

The [impulse renderer](../benchmarks/fir/render.cpp) runs the production EQEngine at a 4 kHz cutoff using 9 or 63 dB/oct fractional slope, or Brickwall. It measures both cut directions at 44.1, 48 and 96 kHz and at all four MPC quality settings (255, 511, 1023 and 2047 taps). The renderer checks the exact reported delay of 127, 255, 511 or 1023 samples, respectively. All 72 configurations produced finite impulses with the expected support.

The [runner](../benchmarks/fir/measure.py) analyzes the impulse on a 131072-point zero-padded FFT grid. Transition width is the distance between the first 0.9 and 0.1 absolute gain crossings, walking from pass band to stop band, with interpolation between frequency bins. Pre-center energy is the percentage of total impulse energy before the reported latency sample. Pre-center peak is relative to the center coefficient. Stop-band peak is the highest response at or below 2 kHz for Low Cut and at or above 8 kHz for High Cut. These are measurement definitions for the fixture.

| Mode | Direction | Transition width (Hz) | Pre-center energy (%) | Pre-center peak (dB rel. center) | Stop-band peak (dB) |
| --- | --- | ---: | ---: | ---: | ---: |
| 9 dB/oct | High Cut | 10616.88 to 14262.09 | 26.83 to 35.59 | −3.23 to −1.83 | −10.60 to −9.73 |
| 9 dB/oct | Low Cut | 5336.97 to 5593.59 | 2.10 to 4.52 | −22.68 to −16.05 | −9.79 to −9.59 |
| 63 dB/oct | High Cut | 1162.18 to 1422.69 | 39.61 to 45.20 | −0.57 to −0.12 | −71.40 to −64.20 |
| 63 dB/oct | Low Cut | 1025.23 to 1276.30 | 3.63 to 8.04 | −21.47 to −14.13 | −65.09 to −57.33 |
| Brickwall | High Cut | 41.63 to 727.00 | 40.78 to 45.81 | −0.48 to −0.10 | −153.57 to −88.20 |
| Brickwall | Low Cut | 41.63 to 727.00 | 4.02 to 9.06 | −20.94 to −13.56 | −143.02 to −72.80 |

At 48 kHz, the Brickwall transition was 363.50, 181.22, 90.61 and 45.31 Hz for the four quality settings. The pre-center measurements characterize linear-phase impulse energy and amplitude. Audibility, release tolerances, device delay handling and actual callback cost still require separate acceptance.

On a little-endian host with NumPy installed, run from the project root:

```sh
cmake -S modules/FractionalSlope/benchmarks/fir -B /tmp/FractionalCutFIR -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/FractionalCutFIR --target render_cut_impulse
python3 modules/FractionalSlope/benchmarks/fir/measure.py /tmp/FractionalCutFIR/render_cut_impulse
```
