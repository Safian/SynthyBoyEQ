# Host benchmark environment

2026-12-01; Linux x86_64 virtualized host, AMD EPYC 9V74, GCC 14.2.0, CMake 3.31.6, Ninja, Release (-O3 -DNDEBUG defaults), scalar double processing, 48 kHz, stereo, fixed Bell filters, 256-frame blocks, 1000 warmup blocks, 4000 recorded blocks per band count. Input copying is outside timed region. No CPU affinity or exclusive system load control. Maximum observed time is not WCET; do not extrapolate to MPC. The source and raw CSV are in this module. No comparison to competing implementations was performed.
