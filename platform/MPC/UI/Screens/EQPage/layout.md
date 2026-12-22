# Layout

The executable [layout composer](compose.py) places existing native gallery fragments in plugin-local coordinates. It validates binding ownership, actual fragment geometry, bounds and available plot area. The default content rectangle is a provisional preview target, not a verified SDK limit.

The graph region is reserved for the existing curve and spectrum adapters. The initial composition covers filter, routing, add-band, frequency, gain, Q, slope, enable, solo and cut mode. It is an unbound diagnostic layout; filter-specific visibility, selected-band navigation, menus, actual host handles, Q-Link, metering and live plot integration remain open. No DSP definitions are copied.

Follow [shared design policy](../../DesignSystem/design.md).
