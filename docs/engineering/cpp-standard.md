# Cpp Standard

Use the C++ standard and flags supported by the audited MPC toolchain (pending). Prefer RAII, explicit ownership, spans or equivalent bounded views, const correctness and small public APIs. Avoid undefined behavior, hidden allocation and unchecked narrowing. Separate scalar reference from optimized kernels only when justified. Do not enable fast-math without numerical and nonfinite tests. Record compiler, target ISA and ABI; do not assume NEON availability until verified.
