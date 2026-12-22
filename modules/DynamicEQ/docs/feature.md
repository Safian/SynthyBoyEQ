# DynamicEQ functionality

Apply signed range-limited dynamic correction to selected EQ bands, independent of static bypass where supported. Gain law, detector and timing are delegated to declared dependencies. Optional automatic threshold tracks a sustained detector reference and uses a mode-dependent margin to distinguish transients or dips. Manual threshold stays stored when automatic mode is selected. Optional automatic timing delegates to [EnvelopeFollower](../../EnvelopeFollower/README.md).

See [parameter contract](parameters.md), [implementation](implementation.md) and [verification](verification.md).
