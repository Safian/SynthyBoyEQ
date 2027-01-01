# SynthyBoy source audit

Observed tree: SynthyBoy develop snapshot `d6cc235743`. Read-only audit on 2026-12-01; not a local build or hardware test. The requested SynthyBoyEQ repository returned HTTP 404 through the connected GitHub integration; it may be absent or inaccessible. No remote changes were made.

## Reuse decisions

- CMake configuration: C++17, CMake 3.22 minimum. Match these for host baseline; pin actual MPC compiler and SDK separately.
- AArch64 toolchain: conservative armv8-a target. Do not copy flags blindly into another ABI.
- Native library catalogue and component instructions: existing native factory recipes, centralized colors and sizes, per-component img/ ownership, isolation tests, registered skin sync. Reuse these contracts instead of building another native component generator.
- Native parameter mapping: existing host index generation; the EQ needs its own parameter registry, not copied index numbers.
- Display instructions: existing component state/draw/input contract, native control ownership and theme policy.
- GPU scene protocol and GPU backend: existing versioned scene and helper process, finite display-list limits, lifecycle, CPU fallback. Adapt EQ curve samples to this interface rather than introducing a renderer. This is source evidence, not proof of EQ integration.
- CPU curve renderer: useful reference for fallback geometry; do not copy it without resolving API compatibility.

## Licensing boundary

The inspected SynthyBoy source files carry AGPL-3.0-or-later notices. The optional overlay build uses upstream code, and skin generation uses upstream components. SynthyBoyEQ has the same author and the same license; what it uses is listed in the [third-party notices](../../../../THIRD_PARTY.md).

## Original audit boundary

This historical audit predates the SDK and MpcKit pins. See the current capability table for what has since been verified.

## 0.2.0 adapter checkpoint

[Component Gallery](../ComponentGallery/README.md) calls the existing native factories through a pinned external checkout. [CurveRenderer](../Components/GPU/CurveRenderer/README.md), [EQCurveDisplay](../Components/GPU/EQCurveDisplay/README.md) and [SpectrumDisplay](../Components/GPU/SpectrumDisplay/README.md) emit data through the existing `SceneBuilder` interface rather than a second renderer. The host tests use a recording scene; actual checkout/SDK not available locally. Opt in after licensing review with `-DSYNTHYBOY_ENABLE_UPSTREAM_REUSE=ON -DSYNTHYBOY_UPSTREAM_DIR=/path/to/reviewed/SynthyBoy` for the upstream-header contract test. No display plane or helper process is started by this test.
