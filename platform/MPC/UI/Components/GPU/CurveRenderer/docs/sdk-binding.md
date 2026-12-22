# SDK binding

Reuse existing SynthyBoy overlay infrastructure after audit; no API assumptions.

Existing [scene protocol](https://github.com/Safian/SynthyBoy/blob/d6cc235743a2d9980eecff881a4e68c6cf7cc338/shell-mpc/overlay/gpu/scene.h) and [helper lifecycle](https://github.com/Safian/SynthyBoy/blob/d6cc235743a2d9980eecff881a4e68c6cf7cc338/shell-mpc/overlay/gpu/gpu_overlay.h) are the reuse boundary. [Audit](../../../../Compatibility/upstream-audit.md). No new renderer is authorized by this mapping.
