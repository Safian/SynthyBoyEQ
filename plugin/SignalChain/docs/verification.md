# Verification

[Component test](../tests/test.cpp) exercises transactional rejection, phase-routing restrictions, summed latency, reset and identity reconstruction. [Engine integration test](../../EQEngine/tests/test.cpp) exercises actual impulse latency, fully bypassed impulse alignment, nonzero static target, all advanced stages, block partition invariance and tracked C++ allocations.

[Host validation](../../../docs/engineering/host-validation.md). Production verification still requires frequency-grid accuracy, dynamic/phase interaction, missing-sidechain transitions, sustained worst-case execution, audio discontinuities and target host delay compensation.
