# Verification

[Tests](../tests/test.cpp) exercise audio output from a committed snapshot, full undo/redo, A/B including latency-changing state, failed recall preserving the active engine, encoded recall and bounded history. Host validation. Tests also cover accepted desired state, invalid live submission, applied transaction telemetry, analyzer packet access, stopped reset to an accepted desired state and refusal of a designed-phase live static recall.

Live static undo/redo tests cover successful history traversal, saturated transaction queue and rejecting history entries with changed stopped-only settings.

Managed tests cover live split/undo/redo, codec recall, queue saturation, audition submission, dynamic add/removal/history and rejecting latency-changing or invalid configurations. Current evidence.

Standalone Release test `test_PresetManager` passed on macOS arm64 with Apple Clang 21. Real temporary directories exercise factory recall, user/default slots, replacement, collision with a competing writer, rejection of a shared or aliased factory/user root, missing, oversized or symlinked input, staging cleanup after a failed rename, and undo/redo after failed reads. Replacing a symlink preserves the factory file. Rejected states and ID exhaustion cannot poison the next accepted edit. Encoding after undo preserves the allocator position and allows a fresh manager to allocate without reusing the undone band's id. A warmed 0-to-128-sample recall rejects an acknowledgment of 127, applies at the correct boundary, blocks edits before polling and accepts the next edit after successful acknowledgment. The tests exercise the component API. MPC file browser, bundled factory content and hardware latency negotiation require device evidence.
