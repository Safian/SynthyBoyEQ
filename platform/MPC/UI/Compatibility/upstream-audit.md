# SynthyBoy source audit

Observed tree: [SynthyBoy develop snapshot](https://github.com/Safian/SynthyBoy/tree/d6cc235743a2d9980eecff881a4e68c6cf7cc338). Read-only audit on 2026-12-01; not a local build or hardware test. The requested SynthyBoyEQ repository returned HTTP 404 through the connected GitHub integration; it may be absent or inaccessible. No remote changes were made.

## Reuse decisions

- [CMake configuration](https://github.com/Safian/SynthyBoy/blob/d6cc235743a2d9980eecff881a4e68c6cf7cc338/CMakeLists.txt): C++17, CMake 3.22 minimum. Match these for host baseline; pin actual MPC compiler and SDK separately.
- [AArch64 toolchain](https://github.com/Safian/SynthyBoy/blob/d6cc235743a2d9980eecff881a4e68c6cf7cc338/cmake/toolchains/aarch64-linux-gnu.cmake): conservative armv8-a target. Do not copy flags blindly into another ABI.
- [Native library catalogue](https://github.com/Safian/SynthyBoy/blob/d6cc235743a2d9980eecff881a4e68c6cf7cc338/docs/ui-components/README.md) and [component instructions](https://github.com/Safian/SynthyBoy/blob/d6cc235743a2d9980eecff881a4e68c6cf7cc338/components/AGENTS.md): existing native factory recipes, centralized colors and sizes, per-component img/ ownership, isolation tests, registered skin sync. Reuse these contracts instead of building another native component generator.
- [Native parameter mapping](https://github.com/Safian/SynthyBoy/blob/d6cc235743a2d9980eecff881a4e68c6cf7cc338/components/native/host_params/host_params.py): existing host index generation; the EQ needs its own parameter registry, not copied index numbers.
- [Display instructions](https://github.com/Safian/SynthyBoy/blob/d6cc235743a2d9980eecff881a4e68c6cf7cc338/shell-mpc/ui/AGENTS.md): existing component state/draw/input contract, native control ownership and theme policy.
- [GPU scene protocol](https://github.com/Safian/SynthyBoy/blob/d6cc235743a2d9980eecff881a4e68c6cf7cc338/shell-mpc/overlay/gpu/scene.h) and [GPU backend](https://github.com/Safian/SynthyBoy/blob/d6cc235743a2d9980eecff881a4e68c6cf7cc338/shell-mpc/overlay/gpu/gpu_overlay.h): existing versioned scene and helper process, finite display-list limits, lifecycle, CPU fallback. Adapt EQ curve samples to this interface rather than introducing a renderer. This is source evidence, not proof of EQ integration.
- [CPU curve renderer](https://github.com/Safian/SynthyBoy/blob/d6cc235743a2d9980eecff881a4e68c6cf7cc338/shell-mpc/overlay/renderer.h): useful reference for fallback geometry; do not copy it without resolving license and API compatibility.

## Licensing boundary

The inspected SynthyBoy source files carry AGPL-3.0-or-later notices. The optional overlay build uses upstream code, and skin generation uses upstream components. Distribution decisions are tracked in the [release plan](../../../../TODO.md#release-candidate). The EQ project has no chosen distribution license.

## Original audit boundary

This historical audit predates the SDK and MpcKit pins. See the [current capability table](README.md) for what has since been verified.

## 0.2.0 adapter checkpoint

[Component Gallery](../ComponentGallery/README.md) calls the existing native factories through a pinned external checkout. [CurveRenderer](../Components/GPU/CurveRenderer/README.md), [EQCurveDisplay](../Components/GPU/EQCurveDisplay/README.md) and [SpectrumDisplay](../Components/GPU/SpectrumDisplay/README.md) emit data through the existing `SceneBuilder` interface rather than a second renderer. The host tests use a recording scene; actual checkout/SDK not available locally. Opt in after licensing review with `-DSYNTHYBOY_ENABLE_UPSTREAM_REUSE=ON -DSYNTHYBOY_UPSTREAM_DIR=/path/to/reviewed/SynthyBoy` for the upstream-header contract test. No display plane or helper process is started by this test.
