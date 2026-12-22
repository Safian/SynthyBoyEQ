# Contract

Own a versioned value-only configuration snapshot of the implemented host engine. Stopped restoration must either construct the complete new engine or leave the active engine unchanged; do not serialize transient DSP/filter/telemetry state. [Implementation](implementation.md) defines the schema and boundaries. User preset/history transactions are owned by [PresetManager](../../PresetManager/README.md).

## Frozen value format

The writer emits `SBEQ-PLUGIN 7` with nested `SBEQ-BANDS 3`. The reader accepts plugin versions 1 through 7 and delegates nested versions 1 through 3 to PresetsAutomation. The [codec](../include/PluginState/PluginState.h) defines the ordered fields, enum ordinals and 65,536-byte limit. Changing existing field meanings, ordinals or order requires a new version and an explicit migration. Unknown records, incomplete required fields and non-whitespace after END fail the entire load. The caller supplies the destination sample rate. An out-of-range setting rejects the snapshot without retuning it. Output monitor selection resets to Off. Audition, live detector history, overlay state and host command flags are outside the format.

This contract covers the plugin value codec. The SDK owns the independent MPC host chunk format and indexed automation.
