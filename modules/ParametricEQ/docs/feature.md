# ParametricEQ functionality

Independent stable band identities, band capacity, selected filter shape, frequency/gain/Q, enable/solo, combined response, and context-sensitive slope. Routing is delegated to [StereoProcessing](../../StereoProcessing/README.md); slope synthesis to [FractionalSlope](../../FractionalSlope/README.md).

See [parameter contract](parameters.md), [implementation](implementation.md) and [verification](verification.md).

## Static gain scaling and phase target ownership

Gain Scale proportionally scales the signed static gain for Bell, Low/High Shelf and Tilt Shelf, and the Flat Tilt slope. It does not change overall audio gain, cut/notch/band-pass/all-pass shapes, or dynamic gain range. The stored per-band values are retained. The [parameter contract](parameters.md) is authoritative; the implementation defines current stopped-only restrictions.

Magnitude-only cut targets are supported by an explicit linear design path; see [FractionalSlope](../../FractionalSlope/README.md) and [SignalChain](../../../plugin/SignalChain/README.md).
