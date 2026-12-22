# Stopped host configuration and codec

[Public API](../include/PluginState/PluginState.h) · [CMake target](../CMakeLists.txt) · [Tests](../tests/test.cpp).

`PluginConfig` groups the public configuration values of [PresetsAutomation](../../../modules/PresetsAutomation/README.md) (static band state), [DynamicEQ](../../../modules/DynamicEQ/README.md), [OutputProcessing](../../../modules/OutputProcessing/README.md), [Limiter](../../../modules/Limiter/README.md), [SignalChain](../../SignalChain/README.md) and [Dither](../../../modules/Dither/README.md). All validation is delegated to the existing public configuration APIs. No duplicate DSP parameter ranges. An optional dynamic slot preserves disabled stored settings, independent from static slot presence. The sample rate is supplied by the caller and must validate the complete target. `prepareEngine` stages a fresh engine and validates every configuration before returning ownership; `restoreEngine` replaces a stopped engine only after successful staging. Invalid data keeps the old engine. Memory allocation failure may propagate; the existing engine is not replaced.

`SBEQ-PLUGIN 1` is the historical 0.1.5 development text schema, classic locale, round-trip precision, bounded input size, explicit output/limiter/advanced/spectral sections, dynamic slot records, and a quoted existing `SBEQ-BANDS` payload rather than a second band serializer. Reject unknown versions, duplicate dynamic slots, malformed records, invalid settings and non-whitespace trailing content. The [format contract](feature.md) fixes enum ordering. A file does not encode process state or delay buffers. The canonical field order is in the codec source.

Only stopped configuration is supported. It is not a host state ABI or a live capture of arbitrary legacy `EQEngine` commands. [PresetManager](../../PresetManager/README.md) owns the coherent control snapshot and staged engine replacement; ordinary audio operations do not mutate that snapshot. The [migration policy](feature.md) applies to these snapshots. Host serialization and automation belong to the adapter.

## 0.1.6 schema migration

The encoder emits `SBEQ-PLUGIN 2` with the new delegated static gain scale, causal phase tap count, spectral density and dynamic automatic-threshold selection. The nested [PresetsAutomation](../../../modules/PresetsAutomation/README.md) value codec owns the cut-slope and Brickwall fields. The decoder accepts both schemas; absent new fields in version 1 take the canonical module defaults. Staging selects the linear-only target mode before building the bank and rejects a magnitude-only cut without its required phase path. The exact field order and validation are owned by the codec source. The [version-1 fixture](../tests/fixtures/v0.1.5-state.txt) was exported by compiling and running the unmodified 0.1.5 codec, not by manually editing a version-2 output. The MPC SDK uses its own host ABI.

## 0.1.7 schema migration

The 0.1.7 encoder emitted schema 3, adding the delegated spectral linking flag. Schemas 1 and 2 are read using the canonical default for the absent flag. Migration tests include the existing v1 fixture and a synthetic v2 record made by removing the new field from a v3 record; the latter is not an independently exported historical fixture.

## 0.1.8 schema migration

State format v4 appends the auto-timing flags to the SPECTRAL and DYNAMIC records. Versions 1–3 remain readable with auto timing disabled. The v2/v3 migration tests construct legacy records from v4; the v1 fixture remains independently exported. See [public codec](../include/PluginState/PluginState.h).

The stopped-only record writer is shared by the full encoder and `sameNonLiveState`. This is a conservative exact comparison on the control thread, not an audio-thread operation or a second schema.

## 0.1.9 schema migration

Schema v5 appends spectral auto threshold and auto range flags. Older schemas use their canonical default; no new persisted audition state. The same stopped-field writer supports comparisons excluding dynamics for compatible live recall. It retains all advanced spectral flags and other stopped-only settings in the comparison. See [codec](../include/PluginState/PluginState.h) and [PresetManager](../../PresetManager/README.md).

## 0.2.0 schema migration

Schema v6 appends the spectral external-sidechain flag, defaulting absent older fields from the canonical spectral schema. Schemas v1–v5 remain readable. The fixed-latency playback budget and transient monitor are runtime choices, not persisted DSP fields.

## 0.2.2 schema migration

Schema 7 adds `NEXT_BAND_ID` (the id counter, `PluginConfig::nextBandId`) and carries persistent band ids inside `SBEQ-BANDS 3`. Schemas 1 to 6 remain readable; their bands receive ids in slot order on decode. The encoder assigns missing ids first, so decode then encode is stable. Ids are not part of the stopped-only comparison.
