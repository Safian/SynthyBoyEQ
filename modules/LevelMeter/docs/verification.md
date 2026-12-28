# LevelMeter verification

The [test](../tests/test.cpp) checks silence, full-scale clipping, an invalid sample, null input and empty blocks. A 1 kHz half-scale cosine at 44.1, 48 and 96 kHz keeps its peak and RMS within 1e-8 for blocks of 1 to 1024 samples. The ballistics are checked with a 50 Hz tone and blocks of 32, 128 and 1024 samples: RMS steady within 0.2 dB, 15 dB fall in one second, hold, latched clip and clearing. The drawing is checked in [test_analyzer_scene.cpp](../../../platform/MPC/SDKAdapter/tests/test_analyzer_scene.cpp).
