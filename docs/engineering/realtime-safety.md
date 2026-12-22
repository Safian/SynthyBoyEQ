# Realtime Safety

Audio callbacks must have bounded work, no allocation, locks, I/O, logging or GPU calls. Prepare buffers and FFT plans outside processing; transfer UI commands through bounded queues with declared overflow behavior. Publish immutable snapshots with lifetime guarantees; never block audio on UI. Define denormal, nonfinite, sample-rate, reset and bypass policies. Test worst-case automation, concurrent UI and teardown.
