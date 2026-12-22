# LookaheadBuffer — verification

[Executable test](../tests/test.cpp) defines the current numeric acceptance checks. Run independently using `cmake -S . -B /tmp/LookaheadBuffer-build && cmake --build /tmp/LookaheadBuffer-build && ctest --test-dir /tmp/LookaheadBuffer-build --output-on-failure`. See [integration evidence](../../../docs/engineering/host-validation.md).

## Qualification on macOS

An absolute-index sequence serves as the reference for delays 0, 1, 2, 3, 63, 64, 65, 127, 128, 129, 2048 and 4093. Three reset epochs each run 9D+137 samples. The test requires exact reconstruction, zero fill, unchanged latency, no stale samples after replacement and preservation of negative zero at zero delay. Capacity changes require replacement outside processing. Reset clears D samples. No live resizing or fractional delay is specified.

The standalone Release executable passed against the [public contract](../parameters.json). The module declares no external DSP dependencies. [Native cost and limitations](benchmarks.md).
