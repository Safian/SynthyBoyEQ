# SDK capability audit

The adapter uses the [SDK pin](../../SDKAdapter/sdk-pin.json) and [MpcKit pin](../../SDKAdapter/mpckit-pin.json). [Host validation](../../../../docs/engineering/host-validation.md) describes the evidence boundary. Physical behavior is tracked in the [release plan](../../../../TODO.md#hardware-preview).

| Capability | Verified locally | Device evidence |
|---|---|---|
| Controls and assets | Generated skin, page geometry and resource validation | All five tabs observed on both devices and a graph drag observed on XL. Full touch, focus and clipping still open |
| Q-Links and automation | Parameter indices and generated maps | Saved project behavior unverified |
| GPU | ARM64 and ARM32 plugin and helper builds, pinned MpcKit scene tests | GPU overlay observed on all five tabs on both devices. Two-instance handoff, GPU restart and independent teardown passed on both models. Broader obscuration checks remain open |
| Telemetry | FFT, EQ and spectral snapshots | Live input/output meters responded on both devices. Device cost and timing still open |
| Host limits | Two effect input channels, no external sidechain bus | Delay compensation and instance discovery unverified |

[Source audit](upstream-audit.md) · [SDK repository](https://github.com/inmusic-software/mpc-plugin-builder-sdk)

## 0.2.7 installation and smoke test

Test package built from `e2c3e7c` with Debian GNU C++ 12.2.0 and the SDK and MpcKit pins above. The package SHA-256 is `6f0582855e8f17d3e39490796a44091b3e6c676f1b175e1540f791ce2d61a42c`. Both effect binaries export `VSTPluginMain`, use a statically linked C++ runtime, and require GLIBC 2.35 or later. The SDK validator reported zero errors. Its sole warning concerned knobs on MPC Sample, which is outside the proposed target set.

| Model | Host | Installation and functional observations |
|---|---|---|
| MPC XL | MPC 3.11.0.12, build `0eac5a29ca0` | ARM64 effect and GPU helper installed. All staged file checksums matched after the host restart. The host opened the saved instance, composited its five tab overlays, processed a MIDI-triggered signal through the insert, and updated the graph and gain after a band drag. |
| MPC Key 61 | MPC 3.11.0.12, build `0eac5a29ca0` | ARM32 effect and GPU helper installed. All staged file checksums matched after the host restart. The host loaded a temporary 0.2.7 insert, composited its five tab overlays and returned to EQ. The insert processed a MIDI-triggered signal and showed input and output meter activity and a spectrum. |

The previous installation files matched the archived 0.2.6 checksums before activation. Both copies were kept for rollback. The device smoke test used the disposable `Sbtest` project. Application-level automation timing, broader simultaneous-instance behavior and long-run target performance remain in the release plan.

The pinned SDK specifies one stereo effect input pair and one stereo output pair. It reads the parameter count at load. Both devices initialized the candidate, and the SDK host simulator exercised its 655 parameters. The 4- and 16-knob saved map checks, simultaneous instance markers, native widget behavior and physical latency compensation remain tracked in the [release plan](../../../../TODO.md#hardware-preview).

### Key 61 True Peak limiter build

The `bb1c718` ARM32 effect and GPU helper installed with matching checksums. The MPC application mapped the installed effect and restored insert 1 from `Eqt.xpj`. The saved `Sbtest.xpj`, `Eqk.xpj` and `Eqt.xpj` checksums matched before and after the probe. The previous installation remains available for rollback.

A separate ARM32 SDK test host on the Key 61 loaded the installed effect through its VST entry point. It applied and read back True Peak mode, a −6 dB threshold and ceiling, and each dither setting. At 128 frames per callback it rendered a deterministic stereo broadband signal, peaking at approximately +6 dBFS before processing. The final float data was measured with the two independent meters from the [limiter verification](../../../../modules/Limiter/docs/verification.md#independent-post-dither-true-peak-check).

| Rate | Dither | FFmpeg true peak | SciPy 16× peak |
| ---: | --- | ---: | ---: |
| 44.1 kHz | Off | −6.64 dBTP | −6.8252 dB |
| 44.1 kHz | 16-bit | −6.64 dBTP | −6.8255 dB |
| 44.1 kHz | 24-bit | −6.64 dBTP | −6.8252 dB |
| 48 kHz | Off | −6.40 dBTP | −6.5645 dB |
| 48 kHz | 16-bit | −6.40 dBTP | −6.5646 dB |
| 48 kHz | 24-bit | −6.40 dBTP | −6.5645 dB |

The test host reported median callback wall times of 0.34–0.38 ms across the six runs. The 44.1 kHz dither-off run had a 4.38 ms maximum against its nominal 2.90 ms block interval. The test host drove callbacks without real-time pacing and wrote the float stream to a temporary file. The result includes scheduler delays and does not establish a hardware underrun. Workload qualification remains under PERF-01.

After the application restart, the known missing-marker state recurred. The current diagnostic showed both EQ page markers missing, and the graph area in the composed capture was blank. Reopening the editor and restarting the helper did not restore it. A full Key 61 restart restored both markers and GPU frames with the same installed build and saved project. The curve cropped from the recovered frame matched the prior qualified capture pixel for pixel. Six MIDI C3 notes then produced input and output meter activity through the live insert. The trigger and recovery without a full device restart remain under OVERLAY-01.

### XL True Peak limiter build

The `bb1c718` ARM64 effect and GPU helper installed with matching checksums. The MPC application mapped the new binary and restored both inserts from the saved `Eqx.xpj` fixture. Both inserts showed GPU frames and MIDI-driven input and output meter activity. Saved project checksums matched after the test. See the [live application and callback measurements](../../../../plugin/EQEngine/benchmarks/mpc-host.md#mpc-311012-results).

The separate SDK test host repeated the six [Key 61 True Peak renders](#key-61-true-peak-limiter-build) against the installed XL binary at the same rates, block size and dither settings. The six corresponding ARM64 and ARM32 float streams matched byte for byte. The highest XL results were −6.40 dBTP from FFmpeg and −6.5645 dB from the independent 16× resampler.

### Key 61 cold-open and signal evidence

After restarting the MPC application, the first confirmed composite arrived 3.7 seconds after tapping the EQ insert, at the resolution of the screenshot probe. The capture read the primary and overlay framebuffers separately for the `crtc-0` display. The installed ARM32 EQ helper was running while DRM plane 38 presented the 310 × 1240 rotated overlay. The active-tab marker and a visible overlay were confirmed for EQ, Dynamic, Analyzer, Stereo and Output, followed by a return to EQ.

On the temporary `Sbtest` insert the MIDI input received six C3 notes (MIDI 48, velocity 78) and the existing synth supplied the stereo input. The first two captured frames after the stimulus began showed activity on both the input and output meters and a non-silent spectrum. Later frames returned to the silent baseline. This checks live signal through the insert on MPC OS 3.11.0.12. The playback smoke test used internal metering.

### Key 61 project recall, GPU recovery and instance removal

In the `Sbtest` session, band 1 was enabled and dragged from the 29.6 Hz default to 99.6 Hz. The project was saved as `Eqk.xpj`. After restarting the MPC application and opening the copy from the Browser, the saved insert reappeared. The cutoff readout, band power indicator and curve plot matched the pre-save capture pixel for pixel. The original `Sbtest.xpj` checksum matched before and after the test.

The live EQ GPU helper was terminated with SIGKILL. A new helper was running and the EQ overlay was composited again within 5.0 seconds of the termination, with the same MPC application process. The overlay remained visible in the first capture while no helper was found. This probe establishes automatic single-instance GPU recovery on Key 61.

Removing the EQ from the open test copy cleared insert 1. The plug-in reported instance destruction, its helper exited, DRM plane 38 became inactive and the MPC application kept running. The saved `Eqk.xpj` remained on disk as the recall fixture.

### XL project recall, GPU recovery and two-instance handoff

The `Eqx.xpj` copy contains two EQ inserts on the same SynthyBoy track. Insert 1 uses a 951 Hz Bell at +5.5 dB. Insert 2 uses a 99.6 Hz Low Cut. After an MPC application restart, opening the copy from the Browser restored both insert positions and distinct states. The test switched 1 → 2 → 1 → 2 through the track FX strip. On all four opens, the insert number, EQ plot and frequency/gain readouts matched the respective pre-save captures pixel for pixel. The device logged separate overlay slots 0 and 1 in the same MPC process.

While insert 2 was open with both instances loaded, SIGKILL terminated the EQ GPU helper. A new helper was active and the correct EQ frame was visible within 3.9 seconds. The MPC application PID stayed constant and both control workers continued reporting the EQ signal-handler heartbeat. The native preset browser hid the overlay and Cancel restored the same insert, graph and readouts.

Removing insert 2 cleared its slot and left insert 1 reopenable with the saved Bell state. Removing insert 1 then cleared the final slot. The device logged both instance destructions, the EQ helper exited and the display state showed only the host primary framebuffer active. The app stayed in the same process, the original `Sbtest.xpj` checksum matched, and the saved `Eqx.xpj` remained on disk as the two-insert recall fixture.

### Key 61 two-instance handoff and independent removal

The open `Eqk` test copy already held a 59.7 Hz Low Cut and a second active band in insert 1. A temporary second EQ was added to the same track and its Low Cut was moved from 499 Hz to 2.01 kHz. After that edit the test opened 1 → 2 → 1 → 2 through the track FX strip. All four captures matched the corresponding current-state reference for insert number, composited EQ curve and frequency/gain readouts.

Removing insert 2 cleared its FX slot and the plug-in logged that instance's destruction. Insert 1 reopened with the same curve, filter type and frequency, gain and Q readouts. Its input and output meters responded to the MIDI test signal. The MPC application PID stayed constant and both the original `Sbtest.xpj` and saved `Eqk.xpj` checksums matched after the test.

### Key 61 vertical EQ marker drag

Installed the 0.2.7 ARM32 build from `80a65a5` with its GPU helper on MPC OS 3.11.0.12. After restarting the MPC application, `Eqt.xpj` restored insert 1 with the 59.7 Hz Low Cut, slope Q, Q 1.82 and band 6 enabled.

An injected 40-pixel upward drag starting 21 pixels below the Low Cut marker moved both the marker and curve upward and raised Q from 1.82 to 2.82. The downward drag returned Q to 1.82. Frequency and the stored gain stayed at 59.7 Hz and −15.0 dB. A horizontal drag moved the cutoff to 76.9 Hz with Q 1.82. On the 2.87 kHz Bell, the upward drag increased gain from −6.6 to −2.8 dB while frequency and Q 0.71 stayed steady. The ARM32 helper was active and the corrected DRM capture showed the composited graph for each gesture.

### Key 61 page markers missing during axis qualification

With MPC OS 3.11.0.12, the 0.2.7 ARM32 build from `f96dddd` loaded the saved EQ insert in `Eqt.xpj`, but the graph area stayed empty. The pinned GPU helper started and reported zero rendered frames. The controller reported `hidden: no view on screen`, with no native page markers detected. The saved insert still displayed the expected 59.7 Hz Low Cut, slope Q and Q 1.82. Switching tabs, reopening the editor, restarting the application and restarting the EQ helper did not restore the graph.

The previously qualified ARM32 build from `80a65a5` reproduced the same empty graph and native editor pixels after an application restart. The two device packages differed only in the effect binary. The restored `f96dddd` build reproduced the issue in a fresh second insert in the same project. The temporary insert was removed without saving. After a full Key 61 restart, the same `f96dddd` installation and unchanged `Eqt.xpj` displayed the graph again. The controller detected both native EQ page markers, identified rotation 90 and selected slot 0. The GPU helper resumed frame output. The cause of the missing native markers remains open.

### Key 61 graph axes and Piano Snap

After recovery, the installed `f96dddd` build was exercised in insert 1 of `Eqt.xpj` using injected single-finger paths and composited DRM captures. Band 6 was tested at Gain Scale 100%, graph range ±12 dB and zoom 100%. For each of the ten filter types, a 36-pixel right drag changed 2.87 kHz to 3.61 kHz and the left drag returned to 2.87 kHz. Horizontal motion preserved the gain and Q readouts.

| Filter | Observed 40-pixel vertical drag |
| --- | --- |
| Bell | Marker followed the drag. Gain went from −6.6 to −2.6 dB and back. |
| Low Shelf, High Shelf | Both markers followed the drag by 40 pixels. Gain went from −6.6 to +1.1 dB and back. |
| Low Cut, High Cut, slope Q | Both markers followed the drag. Q went from 0.71 to 1.10 and back. |
| Notch, Band Pass, All Pass | Marker height, gain and Q stayed fixed. |
| Tilt Shelf | The curve pivoted around the stationary 0 dB marker as the gain moved from −6.6 to −2.6 dB and back. |
| Flat Tilt | Marker height and readouts stayed fixed. The default 0 dB/oct response was flat. |

Both Low Cut and High Cut also passed at a fixed 6 dB/oct. The vertical gestures preserved frequency, marker height, gain and Q. Horizontal gestures moved 2.87 kHz to 3.61 kHz and back.

With Piano Snap enabled and Scale Off (chromatic), band 1 stayed at 59.7 Hz while a vertical drag changed Low Cut Q from 1.82 to 2.82 and back. A right drag snapped the cutoff to 77.8 Hz (E♭2) and a left drag snapped it to 61.7 Hz (B1). Q stayed at 1.82 on both horizontal drags.

On the Dynamic page, band 6 was enabled with manual threshold and the Bell response at 2.87 kHz. A 40-pixel upward drag changed Threshold from −24.0 to −20.2 dB and the downward drag restored −24.0 dB. The detector line displayed the rounded threshold and the marker stayed on the static Bell response. A 36-pixel right drag moved the band to 3.64 kHz and the left drag returned it to 2.87 kHz. Threshold stayed at −24.0 dB during both horizontal drags.

Reloading the disk copy after the gesture probes restored the 59.7 Hz Low Cut with Q 1.82 and a visible GPU graph. The checksums of `Sbtest.xpj`, `Eqk.xpj` and `Eqt.xpj` matched the pre-test values.

### Key 61 EQ band chip selection

The Key 61 test used insert 1 of the saved `Eqt.xpj` fixture. In three baseline 1→6 trials, the first composited capture showed chip 6 and its graph marker selected with the controls still displaying band 1. The updated native panel selects the numbered slot handles directly. The filter list and Q-Links keep their selected aliases, and the control worker reports alias edits to the corresponding numbered controls.

The tested ARM32 effect and TUI passed three 1→6 and three 6→1 trials. The selected chip, filter name, frequency, gain and Q agreed with the settled panel in every first capture. Forward acquisitions started 40–50 ms after injected touch release and completed by 100 ms. Their filter and knob regions matched settled captures pixel for pixel. On band 6, choosing Low Shelf updated the name and response graph without selecting the band again. A native Frequency edit changed only band 6. Band 1 retained Low Cut, 59.7 Hz, −15.0 dB and Q 1.82. Broader automation and Q-Link coverage remains under [MPC-BIND-001](../../../../TODO.md#hardware-preview).

### Dual-architecture native-control candidate

The candidate archive SHA-256 was `4f9ca8bf02466828c3ba66b14f0ce561c9a35424c40617dd057c4a076346fadd`. It combined `598dc92` with the native band-selection fix. Both installations matched their 295-file manifests. The ARM32 effect matched the earlier Key 61 chip-selection binary, and the generated TUI checksum differed from the earlier test skin. In this session the Key 61 stayed in the Instruments workflow after opening a factory template, and the available touch controls did not reach the saved EQ fixture. The original installation and the saved `Eqk.xpj`, `Eqt.xpj` and `Sbtest.xpj` checksums were verified after restoration.

On XL, insert 1 of `Eqx.xpj` passed three 1→6 and three 6→1 chip switches. The first captures began about 40 ms after injected touch release. They showed the selected chip and the complete filter and knob panel matched the settled panel pixel for pixel. Band 1 displayed Low Shelf at +5.5 dB and band 6 displayed Bell at +0.0 dB. Both used 951 Hz and Q 0.71. All five tabs displayed the composited editor. Playback was left stopped because `Eqx.xpj` also contains an older SynthyBoy instrument.

On XL, tapping the already selected Bell left the Filter Type drawer open in both the first and later capture. Selecting Low Shelf applied the new type and closed the drawer. Tapping the Frequency dial outside the drawer dismissed it and preserved the underlying panel. Phase Quality changed from High to Medium on EQ, appeared as Medium on Output Advanced, and changed to High there. The original XL installation and the saved `Eqx.xpj` and `Sbtest.xpj` checksums were verified after restoration. The local qualification evidence is under `build-local/mpc-device-qualification/`.

#### Filter Type reselection follow-up

The follow-up archive SHA-256 was `7e800288b2210054a6e61e025b64513f7cb2b0c293170de34260fc279e3cf7ab`. Only the compiled TUI differs from the original candidate archive. On XL (`Eqx.xpj`) and Key 61 (`Eqt.xpj`), reselecting Bell and Low Shelf each closed the drawer on one touch and preserved the filter and knob panel pixels. Selecting Low Shelf from Bell applied the change and closed the drawer. The list reopened after a 100 ms interval between commands, and touching the Frequency dial outside the drawer dismissed it without changing the panel. From the Key 61 Instruments screen, `hwctl.sh button 52` sent the Main button (private MIDI note `0x34`) through the temporary control shim and opened Main, where the general project browser was accessible. Local test instructions, captures and device receipts are under `build-local/filter-list-qualification/`.

#### Native list acceptance

The same archive passed the touch checks on all 19 list panels on XL and Key 61. The other 18 panels covered changing a value, reselecting the current row, reopening after roughly 100 ms, and dismissing outside the drawer with the underlying control unchanged. On both devices the three-column Slope list applied and reselected `96 dB/oct`. Switching from EQ to Dynamic with Phase Quality open closed the list and preserved the selected value on return to EQ. The EQ Phase Quality field abbreviated `Very High (2047)` to `Very High…` on both devices. The drawer and Output Advanced field displayed the full value. These tests qualify the UI readback with stopped transport. XL also reported `LAT Rejected` during a phase-mode change, so applied latency remains under the signal-chain check.

On Key 61, a focused encoder detent selected Medium from Low and closed the list on EQ and Output Advanced. A backwards detent on the closed EQ field restored Low. Q-Link 1 changed Frequency while the Phase Quality drawer stayed open and preserved its selection. The generated Screen-mode Q-Link maps contain no direct assignments to the 19 list targets. On XL, switching inserts 1 → 2 → 1 with a list open closed the drawer and preserved the independent native readbacks and GPU slots. The Key 61 fixture contained one instance. XL hardware focus, encoder and Q-Link, the Key 61 two-insert list check, and timed automation on both devices remain open.

Opening the native list hid the GPU graph by design so the GPU plane could not cover the host-drawn rows. On both devices the helper PID stayed constant, reported zero plane losses, and the graph region after dismissal matched the pre-open capture pixel for pixel. XL also confirmed that the plugin's KMS plane had no active framebuffer while the list was open. Local captures and the per-device result matrix are under `build-local/list01-qualification/`. A clean host build of the same source passed 71 CTests, 52 isolation configurations, 23 skin tests, the pinned overlay scene, and SDK simulator qualification at 44.1 kHz/128 and 48 kHz/512.

#### Studio skin manual captures

The dual-architecture EQ candidate with archive SHA-256 `88ba7c5779560fa4f0e2e497b5faa2428ef75ee3b749d9fa3bf39b4737c5b84a` used the palette, rotary artwork and sized selector faces from the SynthyBoy Studio visual contract. Three matching selector assets and the active rotary assets are byte-identical to the source `Studio.zip` from `3d826db3e` (SHA-256 `71ff2ab0211b84cf588711735b0bd41606af6cf98384a20124ec20d80a8af54b`). The EQ host bindings, Q-Link maps, GPU markers, effect binaries and helpers match the previous EQ candidate.

The [manual](../../../../usermanual.md#eq) shows 11 GPU-composited frames from each device on MPC OS 3.11.0.12. The capture manifests record the exact archive, live effect, TUI and helper checksums and verify each original 1280 × 800 PNG, the active tab or Analyzer mode and the visible response to the test input. The Stereo, Goniometer and Waveform captures use deliberately asymmetrical processing so the two channels can be distinguished. Both models displayed the full `Very High (2047)` readout on EQ and Output Advanced. Reselecting the current Bell closed the drawer and preserved the filter and knob readbacks. Local capture and control evidence is under `build-local/final-mpc-qualification/`.

Each device saved a separate project with two EQ inserts on this exact candidate. Browser reload after an MPC restart and reopen after removing and reinstalling the candidate preserved both inserts' distinct readbacks and the project and plug-in chunk checksums. The native FX catalogue absence check remains open.

### XL graph axes and Piano Snap

Installed the 0.2.7 ARM64 effect and GPU helper from `1f4f12d` on MPC OS 3.11.0.12. This is the `f96dddd` code used in the Key 61 test. The prior installation was retained and all staged checksums matched after the MPC application restarted. The GPU helper composited the EQ view when insert 1 was opened in the saved `Eqx.xpj` fixture.

Injected single-finger paths exercised both axes for all ten types in band 1 at Gain Scale 100%, graph range ±12 dB and zoom 100%. For every type, a 36-pixel right drag moved 951 Hz to 1.19 kHz and a left drag returned to 951 Hz, with gain and Q steady. On 40-pixel vertical drags, the Bell marker followed the gesture with gain moving from +5.5 to +9.3 dB and back. Both shelf markers moved 40 pixels as gain went from +5.5 to +13.1 dB and back. Low Cut and High Cut in slope Q mode moved their markers as Q went from 0.71 to 1.10 and back. Notch, Band Pass, All Pass and Flat Tilt kept the marker height and readouts steady. Tilt Shelf changed gain like Bell, with the curve pivoting around its stationary 0 dB marker.

Both cuts also passed at a fixed 6 dB/oct. The vertical gestures preserved frequency, marker height, gain and Q. Horizontal gestures moved 988 Hz to 1.24 kHz and back.

With Piano Snap enabled and Scale Off (chromatic), vertical drags changed Bell gain at the original 951 Hz. Horizontal drags snapped to 1.24 kHz (E♭6) and 988 Hz (B5), keeping gain and Q steady.

On the Dynamic page, band 1 used manual threshold with the Bell response at 988 Hz. The vertical drag changed −24.0 dB to −20.2 dB and back. The marker height stayed fixed and the detector line showed the rounded threshold. The horizontal drag moved the band to 1.25 kHz and back to 988 Hz with threshold at −24.0 dB.

Reloading the disk copy restored the 951 Hz Bell at +5.5 dB in insert 1 and the GPU graph was visible. The `Sbtest.xpj` and `Eqx.xpj` checksums matched the pre-test values.
