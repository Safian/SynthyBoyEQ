# InstanceManagement — verification

## Targeted baseline checks

Unique registry IDs, explicit open/close, stale publish rejection, sequence monotonicity, same-grid dB difference, capacity limit and nonfinite rejection.

[Executable test](../tests/test.cpp) · [Executed host evidence](../../../docs/engineering/host-validation.md).

## Production acceptance

See [remaining tasks](../../../TODO.md), [benchmark plan](benchmarks.md) and [global verification policy](../../../docs/engineering/verification.md). The targeted tests do not establish production accuracy, target performance or real-time deadlines.

Standalone Release qualification passed on the [measured host](benchmarks.md). The churn test starts a persistent publisher, a temporary registration worker and a snapshot reader together. It checks 4,096 persistent writes, 2,048 open/publish/close cycles with stale write rejection, and 4,096 snapshots. Sequence parity predicts sample rate and the sequence residue predicts both bins. All snapshot fields must agree exactly. A retained copy survives explicit close. Rate and length mismatches fail comparison. This scheduled test supplements the [mutex and ownership argument](research.md) without claiming exhaustive interleaving coverage.
