# Interaction

Native touch, Q-Link and overlays by default; [Q-Links and cursor](../../DesignSystem/design.md#q-links-and-cursor). Graph hit testing only where native facilities are inadequate. Preserve selected band across page switches. Use [layout](layout.md) and [bindings](bindings.md).

[Graph touch adapter](../../../SDKAdapter/include/SDKAdapter/GraphTouch.h) provides plot-local event dispatch and explicit mode/zoom/snap commands. The native shell must supply actual plot bounds and call invalidation on lifecycle changes. Physical event routing and visual feedback remain unverified.
