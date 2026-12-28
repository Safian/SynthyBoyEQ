# Verification

[Tests](../tests/test.cpp) cover exact full text roundtrip, combined latency from restored settings, rejected invalid configuration without replacing the old engine, invalid dormant spectral fields, duplicate records, wrong version and trailing content. Host validation. An incompatible phase configuration is refused.

Standalone Release test `test_PluginState` passed on macOS arm64 with Apple Clang 21. The suite refuses other version numbers. It rejects every truncated prefix before the complete END token, unknown records, invalid next-ID counters and oversized input. A 48 kHz snapshot reloads at 44.1 and 96 kHz with the monitor cleared. A 19 kHz band fails at 32 kHz and the original engine pointer survives. These checks cover the value codec only.
