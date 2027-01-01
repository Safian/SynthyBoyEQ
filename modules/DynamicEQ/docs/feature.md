# DynamicEQ functionality

The signed Range moves the gain of the band's own filter: at a moving gain gd the static filter and the dynamic stage together are the matched design of the band at gs+gd, where gs is the static gain after Gain Scale. Equal and opposite static and dynamic gain give a flat line. This holds for every slope of the band: the moving gain has the same cascade as a steep Bell or shelf. Bell, Low Shelf, High Shelf (both with their Q) and Tilt Shelf have a dynamic form (`dynamicType`). The other types have none: an enabled config of such a type is refused by `configure`, and `behindBand` switches it off behind such a band while the stored config stays.

Gain law, detector and timing are delegated to declared dependencies. The optional automatic threshold tracks a sustained detector reference and uses a mode-dependent margin to distinguish transients or dips. The manual threshold stays stored when automatic mode is selected. Optional automatic timing delegates to [EnvelopeFollower](../../EnvelopeFollower/README.md).

See [parameter contract](parameters.md), [implementation](implementation.md) and [verification](verification.md).
