# EQMatch

- [Manifest](module.json)
- [Tasks](../../TODO.md)
- [ Feature ](docs/feature.md)
- [ Parameters ](docs/parameters.md)
- [ Mathematics ](docs/mathematics.md)
- [ Research ](docs/research.md)
- [ Implementation ](docs/implementation.md)
- [ Optimization ](../../docs/engineering/shared/dsp-optimization.md)
- [ Verification ](docs/verification.md)
- [ Benchmarks ](docs/benchmarks.md)
- [ References ](docs/references.md)

## Dependencies

See [manifest](module.json) for versioned dependency contracts.

## Baseline public API

[Header](include/EQMatch/EQMatch.h) · [Standalone build](CMakeLists.txt) · [Tests](tests/test.cpp). Dependencies: [manifest](module.json).

[PCM WAV capture API](include/EQMatch/WavCapture.h).

Optional offline compressed import: [FileCapture API](include/EQMatch/FileCapture.h) · [implementation and dependencies](docs/implementation.md).
