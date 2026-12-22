# Architecture

Platform UI → SDK adapter → plugin parameter and signal-chain interfaces → independent DSP modules. DSP has no host/UI dependency. Modules expose public contracts; no private includes across boundaries. UI consumes telemetry snapshots, not DSP state. Module directories remain extractable; dependencies are declared and version resolution is a build responsibility. See [module standard](MODULE_STANDARD.md) and [agent context](engineering/agent-context.md).
