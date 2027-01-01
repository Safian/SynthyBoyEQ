# SDK Adapter

Own host lifecycle, parameter mapping, Q-Link binding, supported audio buses and latency reporting.

- [Band binding bridge](include/SDKAdapter/BandBinding.h)
- [Standalone build](CMakeLists.txt) and [tests](tests/test.cpp)

The bridge delegates continuous normalization and ID validation to [ParameterRegistry](../../../plugin/ParameterRegistry/README.md). Discrete choice ordering is provisional; it is not a published MPC ABI. The caller owns the control snapshot and must synchronize it with preset transactions; queue admission is not confirmation of audio application. No host indices, actual SDK callbacks, skin or hardware results are claimed.

[Page binding](include/SDKAdapter/PageBinding.h) connects the primary Dynamic, Stereo and Output numeric controls and supported toggles (`editConfig` / `readConfig`) using generated module ranges, and rejects absent dynamic configurations, unknown controls and invalid normalized values. MPC parameter registration, live transactions and analyzer controls are owned by the shell. [Integration test](tests/test_pages.cpp).

[EQ actions](include/SDKAdapter/EQActions.h) exposes transient band solo (`EQActions::solo`) via PresetManager.

[Graph interaction](include/SDKAdapter/GraphInteraction.h) provides `Sketch` (`appendPoint` / `fit`) using EQMatch off the audio thread, paired with `hostSketchBank` in [HostBank](include/SDKAdapter/HostBank.h). The live overlay uses [MpcKitAnalyzer](include/SDKAdapter/MpcKitAnalyzer.h) and `LiveGraphTouch`. [Tests](tests/test_graph.cpp).

## Stereo audio I/O

[StereoAudioIO](include/SDKAdapter/StereoAudioIO.h) bridges planar float 2-in/2-out host buffers to PresetManager::process. Scratch is allocated only during explicit stopped preparation. Exact in-place and cross-channel aliasing are supported; partial overlap and invalid channel counts are rejected. Oversized blocks are processed in prepared-size chunks, which also changes internal telemetry/transaction boundaries. No external sidechain bus is advertised. [Regression tests](tests/test_audio_io.cpp). The SDK process callback uses this bridge.

## Experimental VST2 shell

[Shell](src/MPCPlugin.cpp) uses the [pinned SDK](sdk-pin.json), StereoAudioIO and EQEngine. It declares stereo effect I/O, 24 fixed slots with six normalized parameters each, SDK chunk persistence for these parameters, zero-latency baseline and VST entry point. Coefficient preparation is done by a polling control worker; reset handshake avoids resetting queues while the producer is active. The SDK may lazily prepare inside process on unusual host lifecycle sequences; this is not yet a strict real-time guarantee. The registered host IDs, preset limits and applied latency are described below. Build with `-DSYNTHYBOYEQ_BUILD_MPC_PLUGIN=ON -DSYNTHYBOYEQ_MPC_SDK_DIR=/path/to/sdk`.

Static-band registration order, keys and labels are owned by [BandFields.def](../../../plugin/ParameterRegistry/include/ParameterRegistry/BandFields.def). C++ consumes the table directly; the [skin generator](../../../tools/generate-eq-skin.py) reads it. The shell shares BandBinding::decode for preparation and worker updates. Full state-owner integration remains separate.

The fixed-slot shell now owns one PresetManager instead of an independent EQEngine. SDK atomics are a requested-value mailbox; accepted configuration and history belong to PresetManager. The control worker submits changed bands as one static transaction; the audio callback uses the manager exclusively. A quiescent reset/replay handshake preserves accepted desired state without creating duplicate history entries. Full host state export, UI command routing, host acknowledgement and structural latency changes remain open.

[HostControlChanges](include/SDKAdapter/HostControlChanges.h) records persistent DSP input writes in a fixed atomic bitmap after the SDK stores their normalized values. The control worker initializes its snapshot once and reads only marked SDK inputs on its regular polling path. Selected controls still write to their numbered backing parameters, and a live commit that could not be queued is retried using the cached request. Prepare and the consistency checks before state-sensitive transactions retain direct SDK snapshots. The write callback adds no allocation or wait.

The macOS Release comparison against the same source with full SDK input reads passed all 71 CTests for each build. The pinned SDK simulator qualified the sparse build at 44.1 kHz/128 and 48 kHz/512. In the 44.1 kHz/128 ABI comparison, the active spectral output was bit-identical over 131,072 stereo frames and both builds declared and measured 9106 samples of delay. The normal mode declared and measured 914 samples (that version reserved the longest limiter delay). Four host replay steps on the numbered gain inputs of two Bell bands (bands 1 and 6) left the selected band 3 alias unchanged. Separate edits to each band changed the rendered audio, and SDK chunk restore recovered the saved state and its exact settled PCM. The two builds produced bit-identical replay captures over 49,152 stereo frames. Native MPC timing and control-worker cost remain tracked by PERF-01.

## MPC OS 3.11+ Lua host bridge

[HostBridge.h](include/SDKAdapter/HostBridge.h) pairs with the optional pure-Lua companion script in [mpc-host-bridge/SynthyBoyEQHostBridge/](../../../mpc-host-bridge/SynthyBoyEQHostBridge/README.md). On Linux the shell links with a generated `mpc_exports.map` exporting `VSTPluginMain` and the seven `sbeq_bridge_*` callbacks (`sbeq_bridge_heartbeat`, `sbeq_bridge_os_311`, `sbeq_bridge_mode_*`, `sbeq_bridge_popup_*`); [build-mpc-docker.sh](../../../tools/build-mpc-docker.sh) enforces that exact export allowlist. While the bridge is live, [MpcKitAnalyzer.h](include/SDKAdapter/MpcKitAnalyzer.h) hides the overlay and blocks touch/wheel input when `CurrentMode != "Track Edit"` or a covering host popup is open (ignoring `"Q-Links"`), dismisses active host popups through `CloseCurrentPopup()` before falling back to MpcKit's evdev tap injection, and reports `host_bridge` / `host_mode` / `host_popup` / `host_version` in the overlay status file. Display attach failures, refused invalid host edits, and rejected structural requests trigger deduplicated `ShowTUIFeedback` toasts.

The two `KnobOverlay` definitions in `skin/tui-common.json` already carry duplicate `"version": 2` / `"version": 1` keys and `"acceptsHWFocus": "Yes"`; because the SDK adapter writes parameter atomics synchronously (no mailbox-proxied control banks), no `peekPending` layer is needed. `PopupSurface`'s 150 ms opener grace window in upstream `shell-mpc/overlay/list_surface_popup.h` belongs to the pinned public MpcKit checkout and protects screen-owned sub-page lists (`nativeScreenListOpen()`), which SynthyBoyEQ does not use (its dropdowns are flat `MenuOverlay` popups driven by `ChoiceListSession`).

## Versioned factory source

The versioned factory source is [skin/layout.json](../../../skin/layout.json); regenerate it only with `tools/generate-eq-skin.py` (see "Generated native skin" below).

Compile the checked-in source directly, without running the gallery or generator:

```sh
python3 /path/to/SynthyBoy/util/skine_editor/skin_layout.py compile skin build/factory-skin --format modular
```

The five tabs are editable source files. EQ and Dynamic share the selected-band
parameter (161); Dynamic exposes seven independent per-band controls. Host
parameter 0 is a reserved, harmless boolean (the host writes parameter 0 on every
prepare and STOP); bands occupy 1–144 and band-one dynamics 145–151. New
fixed-slot dynamic parameters occupy 192–352, and the selected-band aliases
occupy 353–359. The dynamic correction
tracks each band's frequency, Q and placement; shelf shapes remain shelves,
otherwise the dynamic correction is a bell. The live display uses the exact
frozen-gain correction transfer and the selected slot's detector telemetry.
It represents the target filter configuration with the last measured gain, not
the instantaneous audio-path crossfade. The EQ overlay samples 512 logarithmic
frequency points using prepared DSP coefficients; individual curves show each
band's affected component (L/R/M/S or Stereo), while the combined L/R curves
preserve the ordered routing matrix. The band palette, baseline fill, configured
range shading, live dynamic response and selected marker use the existing GPU
scene primitives; pre/post spectrum uses a separate dBFS scale behind the EQ.
The Dynamic page displays signed applied gain against the configured range.
Drag a numbered EQ marker horizontally to move the band's frequency. When
Piano Snap is on, horizontal motion snaps the frequency. A vertical-only
drag keeps the frequency.

| Filter | Vertical drag |
| --- | --- |
| Bell, Low Shelf, High Shelf | Changes gain so the marker follows the drag at the applied gain scale, within its limits. At 0% scale, the response is flat and the drag leaves gain unchanged. |
| Low Cut, High Cut with slope Q | Changes Q to raise or lower the response at the cutoff. |
| Low Cut, High Cut with a fixed slope or Brickwall | Frequency only. The slope selector controls the response. |
| Notch, Band Pass, All Pass | Frequency only. Q changes the width or phase response without changing the level at the marker. |
| Tilt Shelf | Changes the gain difference between the shelves. The marker shows the 0 dB pivot. |
| Flat Tilt | Moves the pivot. At the default slope of 0 dB/oct the response stays flat. The EQ band panel shows Tilt Slope in dB/oct in place of its Q dial. |

Tap a marker to select it. Drag the Q handle to change Q or the amber handle
vertically to change dynamic range. Both handles stand at least 44 px from the
marker and are taken within 30 px of their centre, the nearer one first.
Double-tap empty plot space to add a Bell; a drag there does nothing.
Hold a marker for 500 ms, then release and tap an enable, dynamic or reset
menu action. A wheel event over the selected marker or Q handle also changes
Q when the kit supplies wheel input. The EQ graph hides the Q handle for fixed cuts, Brickwall and Flat Tilt. The Dynamic graph retains Q for an enabled dynamic band because its detector and correction filter use the shared value.
A band is added only in a factory-reset fixed slot; an edited bypassed slot
is preserved. A bypassed band at exact factory defaults is indistinguishable
from a free slot in the existing host ABI. Reset restores both static and
dynamic factory settings. The native controls and fixed parameter IDs remain
available; the graph sends bounded commands to the control worker, which
validates and commits through the padded DSP owner before notifying the host. Incremental motion from the same drag shares one undo entry. A committed intervening edit starts a new entry.
Dial, Q-Link, touch and automation writes arrive as the same `setParameter` calls, and the pinned SDK passes no gesture marks to the plugin. [EditGestures](include/SDKAdapter/EditGestures.h) therefore groups writes to the same controls that are at most 500 ms apart into one entry ([Surge XT](https://github.com/surge-synthesizer/surge/blob/0e34802f99ecba745c374294f853ed0a860a510c/src/surge-xt/gui/UndoManager.cpp) groups by a similar time window). Automation makes no entry. While the transport runs, a write counts as an edit when it came through an alias, a list or a Q-Link (`ownWrites_`), when the host cannot automate the parameter, or when a finger is on the host's controls (`HostFinger`, from the touches the overlay sees: a drag for a continuous control, a tap for a button or list). Everything else moves the state on without a step. The overlay reads a touch up to a frame late, so a write of the last 100 ms still becomes a step when the finger was down before it. What remains unknown is the data wheel on a dial without an alias: during playback it makes no step. Without the overlay every write is an edit.
The MPC records an edit of a numbered parameter that it did not write itself only between `audioMasterBeginEdit` and `audioMasterEndEdit`. The pinned SDK has no call for them, so [HostEdits](include/SDKAdapter/HostEdits.h) sends them from the control worker around list, Q-Link, graph and band-button edits. An edit ends 250 ms after its last value. Undo, recall, Match, Sketch and state loads use the plain notification. See the [Key 61 measurement](../../../modules/PresetsAutomation/docs/verification.md#band-edits-through-lists-graph-and-q-links-on-key-61).
[Factory programs](include/SDKAdapter/FactoryPrograms.h) are registered by name for the PRESET selector and written as bands. The shell answers `effSetProgram`, `effGetProgram` and `effGetProgramName` itself: `mpc::Plugin::setProgram` of the SDK would mark a state load, which is no Undo step and restarts the engine. A program is written under `programMutex_`, so the control worker takes it as one change. Bypass and the output monitor are left alone. The name of the program is the extra data of the chunk. A host may select the program of a project once more after loading its state; that one selection changes nothing, and the protection ends with it, with another program or with an edit later than 2 s after the load.

No raw plugin pointer or audio-thread gesture processing is used. A rejected
control transaction is retried for at most 500 ms before invalidating queued
gestures. A set of host writes that the engine refuses is tried again part by part (each band, then everything outside the bands on its own), and only the impossible part is taken back. Rejected stays visible until the refused part is edited again, or for 1 s when other edits are accepted meanwhile. The pinned SDK offers atomic parameter reads/stores but no compare-
exchange API; simultaneous automation and graph edits of the same parameter
are best-effort, and the next control tick reconciles a newer host value.

[Host graph tests](tests/test_graph.cpp) exercise equal-value slot moves,
selection by persistent ID, fixed automation addresses, replacement of an
occupied slot, A/B and serialized recall. A restored ID can be identical to
the captured one, so the control worker also invalidates the edit generation
on bank replacement. Sketch commands own one bounded stroke until the worker
copies it. A second stroke cannot overwrite the first while it is queued.
The host test covers queue saturation, invalidation and recovery. It drives
the generation boundary explicitly and leaves physical host input timing to
device verification.

The [pinned overlay decoder](https://github.com/Safian/SynthyBoy/blob/f76d1af7c9f6a1596197797fdbf5ad1a8013591e/shell-mpc/overlay/touch_decoder.h)
supplies only the first contact; actual two-finger pinch is not supported.
The [official SDK UI reference](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/c2a720c87dd68cec2d95fe0382099f9b279c3707/docs/ui-reference.md)
also exposes no multi-contact API. The overlay cannot consume the native
host's input; the interactive plot is deliberately clear of native controls.
Tab/popup exit, obscuring Q-Link panel changes and input timeout cancel gesture
capture. The decoder synthesizes Up on input loss without a cancel flag, so
hardware touch-loss behaviour is part of the manual acceptance test.
The worst-case 24-band scene and gesture entry points are tested against the
upstream GPU protocol limits and CPU fallback.

The Output page binds limiter parameters 359–365. The pinned SDK publishes
latency through VST2 IOChanged but provides no effective-PDC acknowledgement.
The MPC adapter therefore never changes the delay during playback. The reported
latency is that of the active stages only: 0 with the default settings, the
lookahead with the limiter on (plus the true-peak interpolation support in True
Peak mode), and the advanced chain. A limiter edit whose latency fits in the
current budget brings another limiter into the running engine, prepared off the
audio thread, padded to that budget and crossfaded. When it does not fit, enable, mode and
lookahead (held together) stay as the engine runs them, everything else in the
edit goes live and `adv_state` shows Pending. At STOP the exact budget is
applied, upward or downward, once these three settings have rested for 300 ms.
Compatible EQ/dynamic edits keep their existing engine and detector histories.
The MPC does not compensate the reported delay (Key 61).

The Host baseline workflow targets a combined ARM64 and ARM32 test archive
using the pinned SDK and MPC kit, including its shared skin compiler.
The installable archive is not a public release.

Host parameter order is the single table `hostParams()` in `include/SDKAdapter/HostParams.h` (index = position, parameter 0 reserved). `params.lock` lists the ids in index order; `test_MPCHostParams` fails if they differ from the table and prints the keys with `--print` when the table changes on purpose (Open MPC `params.lock` practice). The order freezes with the first release: SCOPE-01 in the task list.

## Generated native skin

`skin/` (tab01 to tab05, `resources/`, Q-Links) is generated by [`tools/generate-eq-skin.py`](../../../tools/generate-eq-skin.py); it supersedes the bootstrap `generate_skin.py` for the factory skin. Do not edit the generated files by hand.

```sh
python3 tools/generate-eq-skin.py --mpckit /path/to/pinned/mpckit            # write skin/
python3 tools/generate-eq-skin.py --mpckit /path/to/pinned/mpckit --check    # diff only, exit 1 on a difference
python3 tools/test-generate-eq-skin.py --mpckit /path/to/pinned/mpckit       # targeted checks (about 20 seconds)
python3 tools/preview-eq-skin.py --mpckit /path/to/pinned/mpckit --out DIR   # flat PNG preview of every view; --banks adds the Q-Link areas and the cursor order
python3 /path/to/mpckit/util/skine_editor/skin_layout.py compile skin OUT/"Plugin Skins" --format modular
```

- Every widget is built from the pinned MpcKit native components (rotary artwork in a focus cell with the `KnobOverlay` value editor, button `action_pictures` / `button`, selector `dropdown_definition`, panel `inset_panel_parts`, name/value labels) with colours and sizes from the component token files. The MpcKit checkout is read only.
- Host indices come from `params.lock` (first line = index 0); choice strings from `HostParams.h`; the Q-Link banks from `QLINKS` in the generator; marker, instance and graph rectangles from `AnalyzerPages` in `MpcKitAnalyzer.h`. The EQ and Dynamic strips bind the selected-band proxy parameters (`selected_*`, `selected_dynamic_*`). `test-generate-eq-skin.py` checks that every bound index exists, that the Overlay Instance handle is the index of `overlay_instance`, that markers and the instance strip equal `AnalyzerPages`, that no native widget overlaps a GPU overlay rectangle and that `skin/` equals the generator output.
- The overlay hook pictures (`eq_*_marker_*.png`, `eq_analyzer_left/right.png`, `eq_overlay_instance.png`) are kept as they are and never rewritten.
- A list field is one focus stop with four parts: the `Data` handle is the choice, `Open` the gate of its list, a touch or `Enter Pressed` runs `Show Overlay`, and the `Q-Link` action names its bank. See [Lists](#lists-indices-682-to-718). Regenerate the skin and its target table together.
- Until the host exposes more parameters, a control without a host parameter is not drawn; see the screen checks.

## Action and per-slot extras block (indices 367 to 502)

[HostActions.h](include/SDKAdapter/HostActions.h) follows the limiter block. Install the matching skin and binary together.

| Index | Id | Kind | Effect |
| --- | --- | --- | --- |
| 367 | `act_undo`, 368 `act_redo` | momentary bool | `PresetManager::undoLivePadded` / `redoLivePadded`, then the stable host parameters are re-encoded |
| 369 | `ab_slot` | choice A / B | leaving a slot stores the current state in it (`saveAB`); the other slot is recalled (`recallLivePaddedAB`), a never stored slot takes over the current state |
| 370 | `act_ab_copy` | momentary bool | stores the current state in the other A/B slot |
| 371 / 372 / 373 | `act_band_add` / `act_band_delete` / `act_band_duplicate` | momentary bool | host-value bank edit (`hostAddBand` 1 kHz bell in the first vacant slot, delete = the selected slot back to factory, duplicate = copy into the first vacant slot), one `commitLivePadded` transaction; add and duplicate move the selection |
| 374 / 375 | `act_band_split`, `split_mode` (L / R, M / S) | momentary bool, choice | `dsp::splitStereoBand` over host values into the first vacant slot; a dynamic or non-stereo band is not split |
| 376 | `selected_solo` | bool | `EQActions::solo` (audition of the selected band; follows the selection; cleared at start and after a state load) |
| 377 | `stereo_mono` | bool | PageBinding `StereoWidth/mono`; follows the width parameter |
| 378 to 382 | `selected_dynamic_mode`, `selected_dynamic_detector`, `selected_dynamic_autoTiming`, `selected_dynamic_autoThreshold`, `selected_dynamic_trigger` | proxies | aliases of the selected slot, same mechanism as the other `selected_*` parameters |
| 383 to 502 | `d<N>_mode`, `d<N>_detector`, `d<N>_autoTiming`, `d<N>_autoThreshold`, `d<N>_trigger` (five per slot, slot-major) | per slot | persisted backing of the proxies; `applyExtraHost` writes the dynamic options after every `applyDynamicHost` |

Actions run on the control worker thread, never in the audio thread. The worker takes its edge baseline from the values present at start and after a state load (and clears restored flags), so a flag stored in a project is never executed. The momentary parameters are cleared by the plugin; the skin binds them with `ResetOnGestureEnd`.

Not exposed because there is no engine function or no host surface for it (display range, zoom, piano snap, sketch and fullscreen are now the graph view block below): an external sidechain source (see below), Auto Tilt of the spectral page (`SpectralConfig` has no such field), the Mode / Type dropdowns of the stereo page (`modules/StereoProcessing/parameters.json` defines no such parameters; Mode is drawn as Stereo / Mono over `stereo_mono`), and the goniometer, correlation and level readouts (overlay content).

## Advanced settings block (indices 503 to 662)

[HostAdvanced.h](include/SDKAdapter/HostAdvanced.h) registers the rows in [AdvancedHostFields.def](include/SDKAdapter/AdvancedHostFields.def). [HostBank.h](include/SDKAdapter/HostBank.h) stores the host values. The value mapping of every new float (linear, logarithmic, skew) is the one of `mpc::Param`, so the skin text and the engine agree.

| Index | Id | Page | Effect |
| --- | --- | --- | --- |
| 503 | `out_gainScale` | Output | `PluginConfig::staticGainScale` (percent of the band gains), live |
| 504 to 507 | `out_autoGain`, `out_autoGainMode` (Estimated / Measured), `out_autoGainCapture`, `out_autoGainDb` | Output | auto gain: Estimated = `estimatedAutoGain` of the AutoGain module from the EQ response; Measured = the gated loudness directly before and directly after the filters, from the analyzer packets (`AutoGainMeasure.h`: switch Measure on, play, switch it off; any length; bypass, balance, width, output gain and limiter are behind the measuring points). EQ Match ([MatchWorkflow](include/SDKAdapter/MatchWorkflow.h)) captures both channels in 2048-sample frames through the gate of the [EQMatch](../../../modules/EQMatch/docs/implementation.md) module; a capture with less than 1 s above the gate is dropped with status `NoSignal`. The value is written to `OutputConfig::autoGainDb`; `out_autoGainDb` is the plugin-written display (and carries the measured value through a project reload) |
| 508, 509 | `phase_mode` (Zero Latency / Natural Phase / Linear Phase), `phase_quality` (Linear Phase: 1023 / 4095 / 8191 / 16383 taps; no effect in the other modes, Natural Phase always has 129) | EQ, Output | `advanced.linearPhaseTaps` / `naturalPhaseTaps`, structural |
| 510, 511 | `out_character` (Clean / Subtle / Warm), `out_oversampling` (Off / 2x / 4x) | Output | `advanced.character`, `advanced.oversampling`, structural. The oversampler belongs to the character stage (`CharacterProcessing`), so Off / 2x / 4x changes the latency only with Subtle or Warm. Default 2x; with Clean the choice is kept but nothing is oversampled |
| 512 | `out_dither` (Off / 16 bit / 24 bit) | Output | `PluginConfig::ditherBits`, live |
| 513 to 519 | `adv_state` (Applied / Pending / Rejected), `adv_latency`, `adv_latency_ms`, `adv_latency_phase`, `adv_latency_spectral`, `adv_latency_character`, `adv_latency_other` | EQ, Dynamic, Output | read-only display parameters written by the plugin (applied total latency and its breakdown) |
| 520, 521 | `spectral_enabled`, `spectral_fft` (512 to 8192) | Dynamic | `advanced.spectralFFT` (0 when off), structural. Off also sets `spectral.bypass`, which acts at once: the stage passes the sound unchanged until STOP removes it and its delay |
| 522 to 527 | `spectral_thresholdDb`, `spectral_rangeDb`, `spectral_density` (percent), `spectral_tilt`, `spectral_attackMs`, `spectral_releaseMs` | Dynamic | `advanced.spectral`, live |
| 528 to 531 | `spectral_autoTiming` (Processing Auto / Manual), `spectral_autoThreshold` (Adaptive), `spectral_autoRange`, `spectral_stereoLink` | Dynamic | `advanced.spectral`, live |
| 532, 533 | `spectral_lowHz`, `spectral_highHz` | Dynamic | range of the spectral stage, live; an end at its limit is open |
| 534 | `spectral_delta` | Dynamic | the output is what the stage takes out; cleared at start and after a state load, not serialized |
| 535 | `sidechain_listen` | Dynamic | `PresetManager::listenSidechain(selected slot)`: the detector signal of the selected band replaces the monitor path; cleared at start, after a state load and for a band whose dynamics are bypassed (it has no detector signal) |
| 536 | `stereo_monitor` (Off / L / R / M / S) | Stereo | `OutputConfig::monitor` (new, `OutputProcessing`): both output channels carry Left, Right, Mid or Side of the final signal; not serialized in the plugin state |
| 537 | `stereo_link` | Stereo | Linked mode: an edit of one half of a split pair (Left / Right or Mid / Side, equal type, frequency, gain, Q before the edit) is copied to the other half (`mirrorLinked`, host-value level) |
| 538 to 542 | `selected_cutSlopeFine`, `selected_cutMode` (Slope / Brickwall), `selected_dynamic_hpf`, `selected_dynamic_lpf`, `selected_flatTiltSlope` | EQ, Dynamic | aliases of the selected slot |
| 543 to 662 | `b<N>_cutSlopeFine`, `b<N>_cutMode`, `d<N>_hpf`, `d<N>_lpf`, `b<N>_flatTiltSlope` (five per slot, slot-major) | | persisted backing: slope in 3 dB/oct steps from 6 to 96 (index 0 = Q), Brickwall, sidechain HPF (20 Hz to 20 kHz, minimum = off) and LPF (20 Hz to 20 kHz, maximum = off; both ends read `Off`). The two cuts are independent, also with the HPF above the LPF |

Times and ratios are logarithmic: Attack from 0.1 ms, Release from 1 ms, Ratio from 1:1 (`PageBinding.h`; the engine also takes 0 ms). The frequency mapping is 10 Hz to 30 kHz at every sample rate, and `plugin::atRate` limits the running engine to 0.49 of the rate while the stored state keeps its value.

Stopped-only settings cannot be automated (`hostParamAutomatable`), nor can the limiter's switch, Lookahead and Mode. They (phase mode and taps, spectral on / FFT size, character, oversampling, and a limiter setting that needs another delay) change the processing latency. The host parameter holds the REQUESTED value (the skin shows it). The plugin applies it at `prepare`, and while the transport is stopped (`ProcessContext::transport.valid && !playing`, `framework/mpc_plugin.h`): the control worker builds a new `PresetManager` with the new fixed budget (limiter latency plus the advanced chain, `latencyBudget`), offers it through `StoppedSwap`, the audio thread takes it only on a stopped block, and the worker then reports the new latency with `Plugin::setLatency` (`audioMasterIOChanged`; the pinned SDK offers no PDC acknowledgement, so whether the MPC re-reads it while running is unverified). If the transport starts first the offer is withdrawn and retried at the next stop. `adv_state` shows Pending until then and Rejected when the engine cannot realise the request; a rejected request falls back to zero latency at `prepare`. A live edit waits while the audio side is busy. An edit that is refused although there is room is invalid: the worker writes the accepted values back to the host parameters, `adv_state` shows Rejected until the next accepted edit, and later edits are not blocked. Example: resonant cuts stacked in linear phase beyond the [design limit](../../../modules/PhaseProcessing/docs/implementation.md#limitations). A host that never reports a valid transport applies only at `prepare`. `SwapFade` fades the output out in the block before the change, keeps it silent for the latency of the new engine and fades it in. A structural choice is a step of the history. The undo history and the A/B store move to the new manager, also at `prepare`, and every entry keeps its own structural settings: Undo, Redo or a recall writes them back to the host parameters and they are Pending like a choice made by hand, while the rest of the entry goes live at once (with the slope fallback below when the running phase mode is not Linear). An entry the engine cannot realise is dropped when Undo or Redo reaches it.

Brickwall and fractional slopes need the stopped linear-phase design (`prepareEngine` refuses them otherwise): while the applied phase mode is not Linear, the slope falls back to the nearest 6 dB/oct step and the request stays pending. In linear-phase mode an edit of a static band designs a new FIR on the control thread, and the running engine exchanges it. Spectral parameters, gain scale, dither and limiter enable, mode and lookahead (when they fit the current budget) go into the same transaction of the running engine. Limiter threshold, ceiling, release and link are edited in the running engine with a 5 ms ramp. Tests: `tests/test_host_advanced.cpp`.

External sidechain is impossible on the MPC SDK: an effect has exactly two audio inputs and no sidechain bus (`framework/mpc_plugin.h`, `PluginInfo::numInputs` and `ProcessContext::numInputs`; `docs/host-contract.md`, "Effect channels"). The skin therefore draws only the internal detector with its HPF, LPF, Listen and the Linked / Free trigger; `DetectorSource::External` and `SpectralConfig::externalSidechain` stay unreachable from the host.

## Q-Links and page views (indices 719 to 802)

| Index | Id | Effect |
| --- | --- | --- |
| 719 to 722 | `view_toolbar`, `view_dynamic`, `view_stereo`, `view_output` | which half of a page is shown. They are host parameters and no `Local/` flags, because the Q-Links follow them |
| 723 to 802 | `q_<tab>_<1 to 16>` | the sixteen knobs of each tab |

`Q-Links.json` maps a knob to one parameter for good. So each knob of a tab has a parameter of its own that stands for the control at its place ([QLinks.h](include/SDKAdapter/QLinks.h), the pattern of the Q router of SynthyBoy). The generator writes the possible targets and their gates to [QLinkTargets.h](include/SDKAdapter/QLinkTargets.h). A write to `q_*` becomes an edit of the target that holds now, recorded and undone like a turn of its dial. The control worker tells the host the value of every knob whose target or value changed, and asks it to read the names again when a target changed; name, unit and text of a `q_*` parameter are those of the target, and empty without one. Stepped targets take one step per six increments of 1/128. A value stored in a project means nothing: after a load every knob is told again.

On the page the dials stay bound to their own parameters. The `Q-Link` action of a control names the first knob of its bank (`QBank`), so a touch chooses the bank.

## 1.0 Extensions (indices 803 to 829)

Appended after the Q-Link table so indices `0..802` stay unchanged:

| Index | Id | Page | Effect |
| --- | --- | --- | --- |
| 803 | `out_delta` | Output | Whole-EQ Delta listening (`OutputConfig::delta`, wet minus delayed dry); transient, cleared on start and state load, not serialized |
| 804 | `selected_dynamic_stereoLink` | Dynamic | Alias of the selected band's dynamic stereo link (`0..100 %`, default `100 %`) |
| 805 to 828 | `d1_stereoLink` .. `d24_stereoLink` | | Persisted per-slot dynamic stereo link (`0..100 %`, `SBEQ-PLUGIN 8`) |
| 829 | `act_view_fit` | EQ | momentary: Range ±12 dB, zoom 100 %, and the graph closes at once to what the bands need |

## Aliases of the selected band

The controls of a band are bound to the `selected_*` aliases on every page. When another band is selected, or automation writes a numbered parameter of the selected band, `refreshProxies` in `MPCPlugin.cpp` moves the aliases, and the control worker reports each one that changed with a plain `audioMasterAutomate`. So the page shows the new value, and the data wheel and the Q-Links go on from it. The EQ and Stereo pages used to hold a copy of each band control for every one of the 24 bands instead, see the cost of closing a page.

## Lists (indices 682 to 718)

Every list opens in the popup of the host (`MenuOverlay`, SDK `docs/ui-reference.md`), as in SynthyBoy.

| Index | Id | Effect |
| --- | --- | --- |
| 682 to 705 | `view_list_<1 to 24>` | gate of list k. [ChoiceListTargets.h](include/SDKAdapter/ChoiceListTargets.h), generated with the skin, names the parameter and the number of choices of the 18 lists in use. The name of the gate is the title of the popup |
| 706 to 715 | `view_list_row_<1 to 10>` | the rows of the page that is shown |
| 716, 717 | `view_list_prev`, `view_list_next` | page buttons, for lists of more than ten choices |
| 718 | `view_list_page` | the page; a list opens on the page of its current choice |

- A touch or a press of the data wheel on the field writes the gate and shows the popup. The data wheel on the closed field steps the choice, because `Data` is the choice itself.
- A row, gate or page press is taken in the setter, answered with the value 0 and never recorded. A row writes its choice like a turn of a dial, so it is recorded and undone.
- The host reports neither the closing of a popup nor offers a way to close it. [ChoiceListSession.h](include/SDKAdapter/ChoiceListSession.h) takes the return of the page markers as the end of a list. After a chosen row the overlay sends one tap beside the popup, through MpcKit `takeNativePopupClose()`.
- While a list is open, touches and the wheel do not reach the graph.
- The [pinned SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/c2a720c87dd68cec2d95fe0382099f9b279c3707/framework/mpc_plugin.h#L489-L542) saves every parameter and restores by ID. The list keys are cleared after each load.

## Graph view block (indices 663 to 681)

[HostView.h](include/SDKAdapter/HostView.h) follows the advanced block. The overlay cannot read host parameters, so the control worker reads the view parameters, resamples the curves for the zoom window (`DisplayTelemetry::sampleEQ(..., &GraphView)`) and publishes the view in every frame (`DisplayTelemetry::view`); hit-testing and drawing share `EQGraphGeometry` (window, range). Nothing runs in the audio thread.

| Index | Id | Effect |
| --- | --- | --- |
| 663 | `view_range` | smallest display range. `GraphRange` in HostView.h opens the graph when a band, the end of a dynamic range or the top of the curve leaves it (5 % room, at most +-33 dB) and takes it back 0.7 s after everything fits again, 5 s during playback; it holds still under a finger on the graph and does not close under a finger on a dial. The parameter itself stays as chosen. Values +-6 / +-12 / +-18 / +-30 dB: `EQGraphGeometry::range`, the dB grid and labels (step 2 / 3 / 6 / 10 dB), the node drag mapping and the sketch mapping (`GraphViewport::setRange` now accepts 18) |
| 664, 665 | `view_zoom`, `view_pan` | zoom 100 / 150 / 200 / 300 / 400 / 600 / 800 %: visible log-frequency window of `GraphView::window`; pan 0 .. 1 slides it. The overlay curves are sampled over the window, the spectrum is drawn over it, the frequency labels (1-2-3-5 steps) follow it; an empty drag of a zoomed graph pans (`GraphAction::Pan`) |
| 666, 667 | `act_zoom_in`, `act_zoom_out` | momentary: one zoom step; zoom 100 % resets the pan |
| 668 | `view_piano` | piano snap: a node drag sends the absolute target (`GraphAction::MoveTo`), snapped by `dsp::pianoSnap` (Interaction module); with several selected bands each snaps to its own note |
| 669 | `view_sketch` | EQ Sketch: a stroke in the graph is collected (at most 128 points, never in the audio thread), handed over as plot-normalized points and fitted to at most 8 bands off the audio thread (`Sketch` / `EQMatch`). What is fitted is the drawn curve less the response of the bands in use; the new bands go into free slots in one undoable `commitLivePadded` transaction. The overlay shows the number of free slots; without one the flag stays on and nothing changes. Otherwise it clears itself after one stroke |
| 670 | `view_fullscreen` | the graph expands over the panels: the skin hides the chip row and the band panel (`IndexedEnabling/0/2/<param>`) and swaps the `eq-main` marker pair for the `eq-full` pair, so the overlay switches to its larger page (`AnalyzerPages` entry 6, region 1256 x 552 from screen y 174; the toolbar stays) |
| 671 | `view_multi` | multi-select: a touch on a band adds it to the `BandSelection` of the control worker, a tap on a member removes it; a drag moves the whole group (`stageGraphEdit` per selected slot; frequency ratio and each filter’s vertical adjustment, or the snapped note). The focused band stays `selected_band`. Members get a cyan ring |
| 672, 673 | `view_spectrum`, `view_keys` | spectrum on / off; keyboard note guides under the curve (a line per C with its name, semitone lines while at least 6 px apart, key strip at the foot of the plot) |
| 674 to 676 | `chip_page`, `act_chip_prev`, `act_chip_next` | the chip row shows 18 chips per page plus the "..." caption and one end chip (page 0: bands 1 - 18 and 24, page 1: band 1 and 7 - 24; `chipShown` / `chipPageFor` in HostView.h), arrows and the page follow the selected band; Add and Delete sit beside the chips |
| 677 to 679 | `analyzer_rta_weighting` (Flat / A / C, display only), `analyzer_rta_average` (0 to 2000 ms, `RTAAnalyzer::update` averaging time), `analyzer_compare` (Off / Reference / Difference: the EQ Match captures over the spectrum) | Analyzer page |
| 680, 681 | `view_scale_root`, `view_scale` | note scale of the key guides and the piano snap ([NoteScale.h](include/SDKAdapter/NoteScale.h), set in the open overflow panel of the EQ toolbar): root C to B and Off / Major / Natural, Harmonic, Melodic Minor / Dorian / Phrygian / Lydian / Mixolydian / Locrian / Major and Minor Pentatonic / Blues. With a scale chosen the guides draw only its notes (root brighter), name them (A3, C4 ...) and a band dragged with piano snap lands on the nearest one; Off keeps every semitone |

Momentary buttons are counted when the host writes them (`MomentaryPresses` in [HostActions.h](include/SDKAdapter/HostActions.h)), so a tap shorter than one control-worker cycle, or one that lands while a filter design is running, is carried out as soon as the engine accepts an edit. Presses restored with a project never run. If the control worker throws, it logs the error, waits, and starts again from the last accepted state with `adv_state` at Rejected; audio is not interrupted.

Every numeric host parameter prints its unit, from its row or from the parameter table ([HostValueText.h](include/SDKAdapter/HostValueText.h)).

Dynamic page: the nodes are touch-interactive (`AnalyzerView` page `Dynamic`, same `LiveGraphTouch`). Dragging a dynamic band changes frequency horizontally and threshold vertically. The numbered marker shows the static EQ response, and the detector readout shows the threshold. Static bands use the EQ page mapping. The Q and amber range handles work as on the EQ page. The GR column (0 .. -24 dB scale) sits beside the IN / OUT meters; the spectral view draws the configured spectral threshold and range over the spectrum (the overlay also shows 96 columns of measured spectral stage correction).

Band colours: [BandPalette.def](include/SDKAdapter/BandPalette.def) is the only table (Studio accents in groups starting at slots 1, 4, 8, 12 and 18). The C++ overlay includes it ([BandPalette.h](include/SDKAdapter/BandPalette.h)), `tools/generate-eq-skin.py` reads the same rows for the native chip colour bars, and `tools/test-generate-eq-skin.py` (`Palette`) and `test_MPCHostParams` fail when they disagree.

Overlay rendering (checked with `tools/preview-overlay.sh`, `tests/preview_overlay.cpp`): band fills use `fillGradient` (strong at the extreme, fading to the 0 dB line), a thin glow line follows each band only where it is not flat, the glow is a feathered stroke (the CPU reference draws no bloom pass, the GPU `glowBegin / glowEnd` is not used so both renderers agree); node numbers are light ink on a rim-lit disc; the vertex budget (65536) drops the thin lines when many dynamic bands fill it.

Analyzer time views: the goniometer draws 1024 points of the last 4096 samples in a square, fading with age, and scales itself between x1 and x16 (the factor is printed). Waveform draws 512 minimum/maximum columns of 128 samples, 1.49 s at 44.1 kHz. Spectrogram and Waterfall keep 192 rows, 2.2 s at 44.1 kHz at speed 1. The time axes print the real span.

## Development log

While `SYNTHYBOYEQ_DEV_LOG` is ON (default during development) the plugin writes `/tmp/synthyboyeq.log` on the device (override: environment variable `SYNTHYBOYEQ_LOG`; 512 KB cap, rotated once to `.1`), including a `CRASH sig=... addr=...` line with a raw backtrace; the module is stripped, so subtract the logged `module base` and resolve with `addr2line`. Read it with `mpc_remote` or `ssh ... tail -f /tmp/synthyboyeq.log`; release builds use `-DSYNTHYBOYEQ_DEV_LOG=OFF`. Source: [DevLog.h](include/SDKAdapter/DevLog.h), test: [test_devlog.cpp](tests/test_devlog.cpp).
