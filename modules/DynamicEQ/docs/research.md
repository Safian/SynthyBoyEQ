# Algorithm candidates

Adopt fixed-pole parallel correction as a first measurable baseline: it uses stable existing filters, needs no changing poles and supports signed gain. Alternatives remain TPT SVF with gain-dependent mixing, state-preserving coefficient interpolation and per-band spectral processing. Compare shape consistency, modulation artifacts, high-Q behavior, numerical precision and target cycle cost. This is not a commercial EQ algorithm claim or a production optimum. [References](references.md).

The initial automatic-threshold candidate is a dB-domain exponential reference, selected for bounded constant memory and existing control-rate integration. Compare to running quantiles, dual-time-constant estimators and robust gated statistics on transient and sustained sources. No measured comparative optimality.
