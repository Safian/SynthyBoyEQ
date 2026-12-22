# Rendering

Consume versioned telemetry, clip to assigned plot, reuse buffers and stop updates when hidden. No DSP computation in renderer.

0.2.0 host adapter: Shared scene emission: validates plot aperture/range and caller scratch, intersects existing clip, emits rows/fill/stroke and attempts to restore clip. Discard any overflowed scene; operation capacity can prevent restoration. Backend point limit and palette come from the caller. Actual upstream scene presentation and interaction remain unverified.
