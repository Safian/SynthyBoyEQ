# InstanceManagement — baseline implementation

Explicit host-neutral in-process registry with bounded instance count, stable IDs for the lifetime of a registry, monotonic spectrum sequences, copy-out snapshots and same-grid difference. Mutex is restricted to non-audio threads; no singleton or implicit host discovery.

[Public API](../include/InstanceManagement/InstanceManagement.h) · [Targeted test](../tests/test.cpp) · [Mathematics](mathematics.md) · [Research](research.md)

## Remaining limitations

Requires a caller-owned shared registry and explicit close; host process architecture, interprocess transport, timestamps/alignment, collision detection and remote parameter editing are unresolved. No MPC instance discovery claim.

No optimality or hardware claim.
