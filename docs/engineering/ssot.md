# Ssot

Every authoritative fact has one owner. Module feature.md owns semantics; module parameters.json owns parameter identifiers, units, defaults and limits; mathematics.md owns equations; implementation.md owns selected algorithm and source links; research.md owns alternatives; verification.md owns acceptance criteria; benchmarks own raw results; module.json owns dependencies and maturity. UI bindings own control-to-contract mapping, layout owns placement, interaction owns gestures. User manual is a workflow and navigation index. Link every named component to its README. Never duplicate rules or manually edit generated views. All tasks live in the root task list. Component documentation records contracts, limitations and evidence. Historical concepts are non-normative. Review prose conflicts manually as well as running link checks.

## Enforcement

Exact duplicate audit fails CI on byte-identical tracked implementation files and reports repeated documentation, assets and configuration. Local parameter contracts remain independent. This is not a semantic clone detector. [VERSION](../../VERSION) owns the build version; static band registration is defined in [BandFields.def](../../plugin/ParameterRegistry/include/ParameterRegistry/BandFields.def), the Q-Link banks in the [skin generator](../../tools/generate-eq-skin.py).

CI also reports normalized C/C++ and Python token clones for review; this is advisory and does not establish semantic equivalence.
