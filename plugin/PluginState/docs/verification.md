# Verification

[Tests](../tests/test.cpp) cover exact full text roundtrip, combined latency from restored settings, rejected invalid configuration without replacing the old engine, invalid dormant spectral fields, duplicate records, wrong version and trailing content. [Host validation](../../../docs/engineering/host-validation.md). 0.1.6 adds migration from the actual [v1 fixture](../tests/fixtures/v0.1.5-state.txt), v2 new-value roundtrip and rejection of an incompatible phase configuration.

V5 roundtrip includes both new spectral flags. Synthetic v4/v3/v2 records exercise migration to canonical defaults, retaining the actual v1 fixture. See [current evidence](../../../docs/engineering/host-validation.md).

Standalone Release test `test_PluginState` passed on macOS arm64 with Apple Clang 21. The suite reads schemas 1–7, including a synthetic v6 record with nested band schema 2 that re-encodes to the original v7 bytes. It rejects every truncated prefix before the complete END token, unknown records, invalid next-ID counters and oversized input. A 48 kHz snapshot reloads at 44.1 and 96 kHz with the monitor cleared. A 19 kHz band fails at 32 kHz and the original engine pointer survives. These checks cover the value codec only.
