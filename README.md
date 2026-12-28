# SynthyBoyEQ

An equalizer for standalone Akai MPC with up to 24 bands, dynamic and spectral processing, an analyzer, stereo tools and a limiter. It runs as an insert effect and has five pages: EQ, Dynamic, Analyzer, Stereo and Output.

![The EQ page on an MPC Key 61](platform/MPC/UI/Screens/EQPage/k61-eq.png)

> **Beta.** Experimental and unofficial, for MPC OS 3.10.1 or later. It was tried on two devices only, an MPC Key 61 and an MPC XL. Start with a copy of your project and use it at your own risk. Not made, supported or endorsed by Akai Professional or inMusic.

## Install

Download the archive for your MPC from the [releases](https://github.com/Safian/SynthyBoyEQ/releases): `armv7` for the MPC Key 61, `aarch64` for the MPC XL. The [user manual](usermanual.md) covers installation, removal and every control. The [changelog](CHANGELOG.md) lists what is new.

Known issue: leaving the EQ page during playback can interrupt the sound for a moment.

## Documentation

- [Architecture](docs/ARCHITECTURE.md) · [Engineering](docs/engineering/README.md)
- [DSP modules](modules/README.md) · [Plugin core](plugin/README.md)
- [MPC UI](platform/MPC/UI/README.md) · [SDK adapter](platform/MPC/SDKAdapter/README.md)

## Build

CMake 3.22+, C++17 compiler and Python 3.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
python3 tools/check-keys.py
bash tools/eq-accuracy.sh
bash tools/eq-report.sh --report
bash tools/rtsan.sh
```

The effect for the MPC is described in the [SDK adapter](platform/MPC/SDKAdapter/README.md). A host build does not prove that a change works on an MPC.

## License

Copyright (C) 2026 Safian Szabolcs. Licensed under AGPL-3.0-or-later (see [LICENSE](LICENSE)). See the [upstream reuse audit](platform/MPC/UI/Compatibility/upstream-audit.md) before reusing upstream code.
