# Oversampling — research and alternatives

Initial investigation: Compare polyphase FIR and halfband IIR; alias, latency and CPU tests.

A host comparison of cascaded FIR halfband stages against the production windowed FIR is recorded in [benchmarks](benchmarks.md). The measured fixture establishes matched response on a coherent tone grid. The production implementation now uses halfband stages whose length was chosen for a flat response up to 20 kHz at 44.1 kHz. See [implementation](implementation.md) and [verification](verification.md). Record primary sources, equations, licensing, constraints, candidate versions and reasons for rejection. Prefer reuse, improve, or invent based on evidence. [References](references.md)
