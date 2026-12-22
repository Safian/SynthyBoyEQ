# PhaseProcessing — research and alternatives

Initial investigation: Compare SOS, corrected IIR and partitioned convolution; test phase and reported latency.

No comparative optimization experiments performed. The initial candidate was implemented as a correctness baseline; see [implementation](implementation.md) and [verification](verification.md). Record primary sources, equations, licensing, constraints, candidate versions and reasons for rejection. Prefer reuse, improve, or invent based on evidence. [References](references.md)

The 0.1.6 causal cepstral candidate gives a different analog-magnitude approximation from the digital IIR. Compare to matched-z and Nyquist-corrected IIR, rational fitting, longer causal FIRs and frequency-domain convolution. Use log-frequency response, phase/group delay, impulse energy, transient artifacts, memory and target cycles; the current candidate only demonstrates feasibility.
