# PresetsAutomation — verification

## Targeted baseline checks

Static band text roundtrip preserves slot and floating values; reject malformed payload, duplicate slot, unknown schema version and out-of-range stored fields; undo/redo, A/B save and recall, redo invalidation; reject incompatible history sample rate and unsaved A/B.

[Executable test](../tests/test.cpp) · [Executed host evidence](../../../docs/engineering/host-validation.md).

## Production acceptance

See [remaining tasks](../../../TODO.md), [benchmark plan](benchmarks.md) and [global verification policy](../../../docs/engineering/verification.md). The targeted tests do not establish production accuracy, target performance or real-time deadlines.

Version 2 roundtrip covers fractional slope and Brickwall, and the legacy decoder rejects noninteger version-1 cut slopes.

The standalone Release test passed on macOS arm64. Reverse-order v1 and v2 fixtures each repeat 32 imports, A/B recalls and undo/redo cycles against manually specified canonical v3 output. At the plugin boundary [MPCBandBinding](../../../platform/MPC/SDKAdapter/tests/test.cpp) exercises 101 normalized steps per continuous field, discrete steps and rejected values. [Automation21](../../../integration/tests/Automation21.cpp) checks event boundaries including character at sample 32, limiter at 37 and dither at 96. Those integration targets are separate from the standalone test. They exercise host-side contracts, not actual MPC event delivery.

## Native MPC automation timing

The [pinned SDK setter](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/c2a720c87dd68cec2d95fe0382099f9b279c3707/framework/mpc_plugin.h#L774-L777) receives an index and normalized value. The adapter's control worker reads the current host values and submits accepted changes to the engine. A native device test therefore measures delivery order, coalescing and delay to application relative to observed block and transport positions. It also checks numbered-slot automation, selected aliases and Q-Link behavior after STOP, reprepare and project reload. Explicit intra-block sample offsets are exercised through the internal engine API in Automation21.

Reuse the transport and readback procedure exercised in SynthyBoy's MPC automation measurements m-1008 and m-1009. In a disposable EQ project, select an unused sequence, enable Automation Write, locate to zero, start playback using the host's Receive MMC port, and record two independent lanes. Use a numbered band choice and a continuous band control with distinct non-default values. Switch to Automation Read, locate to zero and replay with a different band selected. Compare the host index, normalized value and ordered write with the value applied by the EQ to the same instance and engine generation. Record the block of each write and its first applied block. A write from an earlier block or another instance cannot establish first-block delivery. On a device with Receive MMC disabled, capture the setting before changing it and restore it after the trial. A stopped-only setting such as Phase Quality also requires the separate STOP and applied latency check.

### Two numbered Gain lanes on both MPCs

The diagnostic archive `20c04c875e083672242af6b75c41291261691ae170b613cf9411fbd398b0952f` traced SDK setter, accepted configuration and active audio filter state separately. The test recorded band 1 and band 6 Gain in separate Write passes on an unused sequence with Loop Off. After MMC Locate Zero, two touch-free Read passes on each device ran with band 3 selected. The host wrote the same ordered gain values to `b1_gainDb` (index 2) and `b6_gainDb` (index 32) in both passes on each device. The selected `b3_gainDb` control (index 14) received no setter writes and stayed at 0 dB in the active filter bank throughout.

| Device | Host writes per Read | Matched setter, accepted and active audio values per Read | Observed application delay |
| --- | --- | --- | --- |
| MPC Key 61 | Band 1: 22. Band 6: 18. | Band 1: 21 and 21. Band 6: 18 and 16. | 1–7 host blocks |
| MPC XL | Band 1: 73. Band 6: 65. | Band 1: 72 and 72. Band 6: 65 and 65. | 1–6 host blocks |

The order and block positions relative to the first observed playing callback matched across the Key 61 replays. The XL's second replay had a uniform two-block offset relative to that reference. The log sampled the active audio state, so a missing match can reflect telemetry coalescing. The observed ranges and block comparisons establish Gain lane isolation and repeatable host delivery in this fixture. Native intra-block offsets, interpolation between writes, choice automation, project reload, and moves that reorder band identities require separate checks. Local traces and device receipts are under `build-local/numbered-automation/`.

For the loaded playback follow-up, pair the existing setter and applied-state trace with two internal stereo resamples after independent MMC Locate Zero commands. Use a repeatable, continuously audible input through the two EQ bands, then replay in Read with a third band selected and active drawing. Align each take on the first expected transient, compare automation change timing, and count unexpected silent or repeated 128-frame regions. Record native playback XRUN evidence separately. SynthyBoy's m-1164 and m-1165 used this capture method and found a local 32-sample offset between takes on both models. Verify timing against the EQ trace before interpreting sample differences as a regression.

Run the [replay analyzer](../../../tools/inspect-mpc-replay.py) with Python and NumPy on the 44.1 kHz, stereo, 24-bit PCM exports. It reports the frame of the first audible onset, the longest quiet and repeated runs, and the beat-by-beat lag after onset alignment. Use the actual sequence tempo and a continuous nonrepeating fixture. The existing SynthyBoy takes for both models reproduce the recorded repeat and lag results.

```sh
python3 tools/inspect-mpc-replay.py pass-a.wav pass-b.wav --bpm 120
```
