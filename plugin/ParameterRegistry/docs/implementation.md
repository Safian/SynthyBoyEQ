# Internal registry and command transport

[Registry API](../include/ParameterRegistry/ParameterRegistry.h) owns provisional internal slot/field IDs and normalized conversion. It consumes the generated [ParametricEQ contract](../../../modules/ParametricEQ/parameters.json). Numeric frequency/Q use logarithmic mapping, gain linear mapping. The frequency mapping is the same at every sample rate; `plugin::atRate` limits the running engine to 0.49 of the rate. IDs identify slots; the persistent band identity is `BandConfig::id` (see [PresetsAutomation](../../../modules/PresetsAutomation/docs/implementation.md)), not a registry ID. Host indices are frozen by `platform/MPC/SDKAdapter/params.lock`.

[Queue API](../include/ParameterRegistry/SpscQueue.h): one producer and one consumer, acquire/release index handoff, bounded storage with rejection of new items on full; no blocking, allocation or overwrite. Reset/destruction only with both endpoints stopped. The atomics must be always lock-free on the compilation target. Cross-thread tests: [test](../tests/test.cpp). No physical device or TSan evidence yet.

The producer-only `canPush()` exposes bounded free capacity without reserving it. Under the declared single-producer contract, a successful check remains sufficient for its next push if no other push intervenes. This supports the ordered two-queue transaction publication in [EQEngine](../../EQEngine/README.md); it is not a multi-producer reservation API.

## Host ID map is not serialized separately

The SDK chunk stores every parameter by its `id` string (`MPCP` v2: id, plain and normalised value; `internalLoadState` matches by id, `mpc_plugin.h`), so a project restores by key whatever the index. The index-bound data (automation lanes, Q-Link maps, skin `Parameter N`) lives in the host and cannot be repaired by the plugin. A second key-to-index map in the plugin state would add nothing: the index is held by `platform/MPC/SDKAdapter/params.lock` and `test_MPCHostParams`. Persistent band ids are not host parameters and are not saved in the chunk: after a project load they are assigned again in slot order, which is enough because nothing outside the plugin refers to them.
