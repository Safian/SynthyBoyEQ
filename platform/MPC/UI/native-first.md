# Native First, GPU Fallback

Use direct native widget, styled native widget, native composition, then minimal hybrid extension, in that order. GPU only for functionality the native kit cannot adequately provide, e.g. animated EQ curves. Reuse existing SynthyBoy GPU layer; do not build a parallel UI toolkit. Keep native controls, focus, touch, Q-Link, overlays and static elements when suitable. Every fallback needs a documented limitation and hardware test. See [source audit](Compatibility/upstream-audit.md) for the existing implementation and remaining validation.
