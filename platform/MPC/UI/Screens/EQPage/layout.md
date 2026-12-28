# Layout

The shipped page is `page_eq` in [generate-eq-skin.py](../../../../../tools/generate-eq-skin.py): toolbar (power, undo and redo, A/B, spectrum and keyboard, EQ Sketch, graph zoom, range, full screen, more), graph, band row and band panel (power, solo, duplicate; Band, Freq, Gain and Q or Tilt Slope; type and slope; routing and split; phase). The ⋮ button swaps the zoom group for Snap, scale root, scale. Slope shows a control for Low Cut and High Cut only. The composer below is the earlier prototype.

The executable [layout composer](compose.py) places existing native gallery fragments in plugin-local coordinates. It validates binding ownership, actual fragment geometry, bounds and available plot area. The default content rectangle is a provisional preview target, not a verified SDK limit.

The graph region is reserved for the existing curve and spectrum adapters. The initial composition covers filter, routing, add-band, frequency, gain, Q, slope, enable, solo and cut mode. It is an unbound diagnostic layout; filter-specific visibility, selected-band navigation, menus, actual host handles, Q-Link, metering and live plot integration remain open. No DSP definitions are copied.

Follow [shared design policy](../../DesignSystem/design.md).
