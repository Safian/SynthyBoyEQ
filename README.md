# SynthyBoyEQ

Parametric, dynamic and spectral EQ for standalone Akai MPC. Current objective: a hardware-testable, native-first five-tab effect plugin on MPC XL (aarch64); Key 61 compatibility remains a secondary target.

- [Current development version](VERSION)
- [User manual](usermanual.md)
- [Architecture](docs/ARCHITECTURE.md)
- [DSP modules](modules/README.md) · [Plugin core](plugin/README.md)
- [MPC UI](platform/MPC/UI/README.md) · [SDK adapter](platform/MPC/SDKAdapter/README.md)
- [Verification](docs/engineering/host-validation.md) · [Engineering policies](docs/engineering/README.md)

## Build

CMake 3.22+, C++17 compiler and Python 3.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
```

The optional SDK effect shell is documented in the SDK adapter. Host builds do not prove MPC hardware compatibility. The generated skin and compiled overlay require device verification before release.

## License

Copyright (C) 2026 Safian Szabolcs. Licensed under AGPL-3.0-or-later (see [LICENSE](LICENSE)). See the [upstream reuse audit](platform/MPC/UI/Compatibility/upstream-audit.md) before reusing upstream code.
