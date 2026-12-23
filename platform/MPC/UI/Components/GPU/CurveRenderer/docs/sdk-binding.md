# SDK binding

Reuse existing SynthyBoy overlay infrastructure after audit; no API assumptions.

Existing [scene protocol](https://github.com/Safian/SynthyBoy/blob/main/shell-mpc/overlay/gpu/scene.h) and [helper lifecycle](https://github.com/Safian/SynthyBoy/blob/main/shell-mpc/overlay/gpu/gpu_overlay.h) are the reuse boundary. [Audit](../../../../Compatibility/upstream-audit.md). No new renderer is authorized by this mapping.
