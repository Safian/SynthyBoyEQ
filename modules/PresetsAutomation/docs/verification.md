# PresetsAutomation — verification

## Targeted baseline checks

Static band text roundtrip preserves slot and floating values; reject malformed payload, duplicate slot, unknown schema version and out-of-range stored fields; undo/redo, A/B save and recall, redo invalidation; reject incompatible history sample rate and unsaved A/B.

[Executable test](../tests/test.cpp) · Executed host evidence.

## Production acceptance

See remaining tasks, [benchmark plan](benchmarks.md) and [global verification policy](../../../docs/engineering/verification.md). The targeted tests do not establish production accuracy, target performance or real-time deadlines.

The roundtrip covers fractional slope and Brickwall. Every other version number is refused.

The standalone Release test passed on macOS arm64. A reverse-order fixture repeats 32 imports, A/B recalls and undo/redo cycles against manually specified canonical output. At the plugin boundary [MPCBandBinding](../../../platform/MPC/SDKAdapter/tests/test.cpp) exercises 101 normalized steps per continuous field, discrete steps and rejected values. [Automation21](../../../integration/tests/Automation21.cpp) checks event boundaries including character at sample 32, limiter at 37 and dither at 96. Those integration targets are separate from the standalone test. They exercise host-side contracts, not actual MPC event delivery.

## Native MPC automation timing

The [pinned SDK setter](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/c2a720c87dd68cec2d95fe0382099f9b279c3707/framework/mpc_plugin.h#L774-L777) receives an index and normalized value. The adapter's control worker reads the current host values and submits accepted changes to the engine. A native device test therefore measures delivery order, coalescing and delay to application relative to observed block and transport positions. It also checks numbered-slot automation, selected aliases and Q-Link behavior after STOP, reprepare and project reload. Explicit intra-block sample offsets are exercised through the internal engine API in Automation21.

Reuse the transport and readback procedure exercised in SynthyBoy's MPC automation measurements m-1008 and m-1009. In a disposable EQ project, select an unused sequence, enable Automation Write, locate to zero, start playback using the host's Receive MMC port, and record two independent lanes. Use a numbered band choice and a continuous band control with distinct non-default values. Switch to Automation Read, locate to zero and replay with a different band selected. Compare the host index, normalized value and ordered write with the value applied by the EQ to the same instance and engine generation. Record the block of each write and its first applied block. A write from an earlier block or another instance cannot establish first-block delivery. On a device with Receive MMC disabled, capture the setting before changing it and restore it after the trial. A stopped-only setting such as Phase Quality also requires the separate STOP and applied latency check.

### Two numbered Gain lanes on both MPCs

The diagnostic archive `20c04c875e083672242af6b75c41291261691ae170b613cf9411fbd398b0952f` traced SDK setter, accepted configuration and active audio filter state separately. The test recorded band 1 and band 6 Gain in separate Write passes on an unused sequence with Loop Off. After MMC Locate Zero, two touch-free Read passes on each device ran with band 3 selected. The host wrote the same ordered gain values to `b1_gainDb` (index 2) and `b6_gainDb` (index 32) in both passes on each device. The selected `b3_gainDb` control (index 14) received no setter writes and stayed at 0 dB in the active filter bank throughout.

| Device | Host writes per Read | Matched setter, accepted and active audio values per Read | Observed application delay |
| --- | --- | --- | --- |
| MPC Key 61 | Band 1: 22. Band 6: 18. | Band 1: 21 and 21. Band 6: 18 and 16. | 1–7 host blocks |
| MPC XL | Band 1: 73. Band 6: 65. | Band 1: 72 and 72. Band 6: 65 and 65. | 1–6 host blocks |

The order and block positions relative to the first observed playing callback matched across the Key 61 replays. The XL's second replay had a uniform two-block offset relative to that reference. The log sampled the active audio state, so a missing match can reflect telemetry coalescing. The observed ranges and block comparisons establish Gain lane isolation and repeatable host delivery in this fixture. Native intra-block offsets require separate checks. Choice automation, interpolation, project reload and band moves were checked in the [Key 61 round below](#band-edits-through-lists-graph-and-q-links-on-key-61). Local traces and device receipts are under `build-local/numbered-automation/`.

### Band edits through lists, graph and Q-Links on Key 61

Measured on 2026-12-26 with MPC OS 3.11.0.12 at 44.1 kHz and 128 frames, on an unused sequence with Loop Off. The traced archive `71d2ac77609d13fa5e9fe081bcd48dd8eeaa324530dfa75dedba04e0764bb42e` is the source of `f673b8b` plus the setter, notification and filter-state trace.

An edit through a selected-band alias, a list or the graph changes a numbered parameter that the MPC did not write itself. The plug-in reported it with `audioMasterAutomate` alone. The control moved, and Write mode recorded nothing: two Read passes delivered no writes to the edited parameters, while a dial bound directly to its parameter recorded and replayed 37 of 37 values. With `audioMasterBeginEdit` before the first value and `audioMasterEndEdit` after the last one, the MPC records the edit. JUCE's VST2 host code treats the three messages the same way: [Automate reports a value, BeginEdit and EndEdit open and close a change gesture](https://github.com/juce-framework/JUCE/blob/master/modules/juce_audio_processors_headless/format_types/juce_VSTPluginFormatImpl.h).

| Edit in Write mode | Values reported | Values written per Read pass, band 3 selected |
| --- | --- | --- |
| Filter type list, band 1 | 3 | 3 |
| Graph drag, band 6 frequency and gain | 40 and 40 | 40 and 40 |
| Q-Link 1, band 1 frequency | 36 | 36 |
| Dynamic page of band 1: threshold drag, On, Expand | 5, 1 and 1 | 5, 1 and 1 |

The host writes the first value of each lane at MMC Locate Zero and the others during playback. It skips a value that the parameter already has, so the two switches were replayed in a pass that followed switching them back by hand. All replays delivered the same ordered values. Band 3 received no writes and its active filter did not change.

- The host does not interpolate. A pause of 249 blocks (0.72 s) in the graph drag replayed without any write in between. Every value came at most two blocks away from its recorded distance to the start of playback.
- Selected-band aliases are not automation targets. The host caches "can be automated" for every parameter and leaves out those that answer no (SDK host contract, load sequence, step 4). `selected_band` and all `selected_*` parameters answer no. The host wrote 51 alias values in the Write passes and replayed none.
- STOP left the last automated values in the active filters.
- A separately saved project, loaded again after an application restart, replayed the same ordered values.
- "Next slot" moved band 1 with its Dynamic settings to slot 2 and the selection followed. Undo and Redo now take the selection along as well. The lanes stay on the numbered slot: after the move they changed slot 1, not the moved band.
- Reset of band 3 during playback changed band 3 only. An A/B recall during playback applied at once, then the running lanes continued.
- On all five pages each Q-Link wrote the parameter of the generated map. The EQ page uses three, Dynamic, Stereo and Output use four, Analyzer none. The bank button did not change the assignment.

Undo, Redo, A/B recall, state loads, EQ Match, Sketch and mirrored values keep the plain notification and are not recorded.

The [ABI test](../../../platform/MPC/SDKAdapter/tests/test_choice_list_host.cpp) covers two cases without a device. A lane that writes an impossible band beside a valid Output Gain lane: only the band is taken back, the gain keeps every value and the settings readout shows Rejected. A buffer size change, after which the host prepares the effect again: parameters, reported delay and output level stay. The sample rate of the MPC is fixed at 44.1 kHz (SDK host contract).

MPC XL runs the same source and gets the short check of the release rehearsal. Local traces are under `build-local/band-automation/`.

### Undo, A/B and programs beside running lanes on Key 61 (2027-01-01)

MPC OS 3.11.0.12, 44.1 kHz / 128 frames, EQ page open and drawing, traced build. Lanes: Gain of band 1 (56 points), Gain and Frequency of band 2 (59 points), played in Read with band 3 selected.

| Case | Result |
| --- | --- |
| Two passes from MMC Locate Zero | the same values in the same order, 0 to 1 block apart; each one in the filter 1 to 7 blocks after the host wrote it; no transaction refused; band 3 untouched |
| Gain of band 3 by hand, then four times Undo and Redo | band 3 alone moves; all 244 states of bands 1 and 2 are on their lanes |
| Four A/B switches | all 172 states of bands 1 and 2 are on their lanes |
| Side B, a program from the PRESET list, Undo, back to A and B | first run without lanes: one Undo takes the whole program back, side A keeps its own |
| The same, and two more programs, beside the running lanes | found and fixed: Undo brought back the lane values from before the program. Now the lanes keep bands 1 and 2, and only the values of the program itself are off them, until the next point of the lane (1 to 4 of 178 to 188 states per pass) |
| Init program as a full reset, Undo, Redo | the same: 4 of 184 states, until the next point of the lane |

The [host test](../../../platform/MPC/SDKAdapter/tests/test_choice_list_host.cpp) `timeline` ran on Key 61 against the installed clean build (`synthyboyeq-arm32.so` `284dc8e4…`), with a lane that writes a new value in every block:

| Case | Result on Key 61 |
| --- | --- |
| Undo, side A or B, reset beside the lane | level never leaves the lane |
| Stored state or program beside the lane | its own value sounds until the next write of the lane: 8 to 16 ms, settled after 14 to 21 ms, in some runs not at all |
| Impossible request among good ones | only that one is taken back, after 1.6 s; the others stay |
| Delay changes at STOP, seven settings up to 16383 samples | nothing changes before STOP; silent for the new delay and 7.8 ms |
| Host prepares the effect again (128 and 256 frames) | the call returns at once; full output after the new delay and at most 35 ms |

The PCM stream kept its trigger time in every pass, so there was no XRUN restart. Before this round Undo and A/B brought back values that a lane had left. The browser of the MPC did not accept an injected tap on a saved preset, so loading a file that was saved on side B is covered by the host test only.

The analyzer beside the lanes, EQ page open, per second of playback:

| Load | Lost packets | Pictures per second | Longest pass of the control thread |
| --- | --- | --- | --- |
| Programs, Undo and A/B, Zero Latency | 0 | at least 28 | 14 ms |
| Band dragged without a pause, Linear Phase with 16383 taps, before | 22 to 25 % (69 to 89 of about 350) | 14 to 16 | 108 ms |
| The same, now | 0 | 15 to 16 | 84 ms |
| A/B and a program, Linear Phase with 16383 taps, now | 0 | 13 to 19 | 115 ms |

The queue holds 93 ms, and the design of one long filter took longer. The control thread now empties the queue [between the parts of a design](../../../plugin/SignalChain/docs/implementation.md#edits-while-playing). The gap that remains is the one at STOP, when a new engine starts its own stream.

For the loaded playback follow-up, pair the existing setter and applied-state trace with two internal stereo resamples after independent MMC Locate Zero commands. Use a repeatable, continuously audible input through the two EQ bands, then replay in Read with a third band selected and active drawing. Align each take on the first expected transient, compare automation change timing, and count unexpected silent or repeated 128-frame regions. Record native playback XRUN evidence separately. SynthyBoy's m-1164 and m-1165 used this capture method and found a local 32-sample offset between takes on both models. Verify timing against the EQ trace before interpreting sample differences as a regression.

Run the replay analyzer with Python and NumPy on the 44.1 kHz, stereo, 24-bit PCM exports. It reports the frame of the first audible onset, the longest quiet and repeated runs, and the beat-by-beat lag after onset alignment. Use the actual sequence tempo and a continuous nonrepeating fixture. The existing SynthyBoy takes for both models reproduce the recorded repeat and lag results.

```sh
python3 tools/inspect-mpc-replay.py pass-a.wav pass-b.wav --bpm 120
```
