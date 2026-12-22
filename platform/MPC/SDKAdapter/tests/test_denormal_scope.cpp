#include <SDKAdapter/DenormalScope.h>
#include <cstdint>
#include <iostream>
#include <limits>

#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " #x "\n"; return 1; } } while (0)

#if defined(__GNUC__) || defined(__clang__)
#define SBEQ_NOINLINE __attribute__((noinline))
#else
#define SBEQ_NOINLINE
#endif

namespace {

SBEQ_NOINLINE float mulSubnormalFloat(float a, float b) noexcept {
 return a * b;
}

SBEQ_NOINLINE double mulSubnormalDouble(double a, double b) noexcept {
 return a * b;
}

}

int main() {
 using namespace synthyboy::mpc;
#if defined(__arm__) || defined(__aarch64__) || defined(__x86_64__) || defined(__i386__)
#if defined(__aarch64__)
 constexpr std::uint64_t kRoundingMask = (3ull << 22);
#elif defined(__arm__)
 constexpr std::uint32_t kRoundingMask = (3u << 22);
#else
 constexpr std::uint32_t kRoundingMask = (3u << 13);
#endif

 // 0 -> 1 -> 0 transition and rounding-mode preservation
 writeFpControl(readFpControl() & ~kFlushToZeroBit);
 const auto baseline = readFpControl();
 CHECK((baseline & kFlushToZeroBit) == 0);
 {
  FlushDenormalsScope scope;
  const auto inside = readFpControl();
  CHECK((inside & kFlushToZeroBit) == kFlushToZeroBit);
  CHECK((inside & kRoundingMask) == (baseline & kRoundingMask));

  volatile float f = std::numeric_limits<float>::min() * 0.5f;
  volatile double d = std::numeric_limits<double>::min() * 0.5;
  CHECK(mulSubnormalFloat(f, 0.5f) == 0.0f);
  CHECK(mulSubnormalDouble(d, 0.5) == 0.0);
 }
 CHECK(readFpControl() == baseline);

 // 1 -> 1 transition (already enabled)
 writeFpControl(baseline | kFlushToZeroBit);
 const auto already = readFpControl();
 {
  FlushDenormalsScope scope;
  CHECK((readFpControl() & kFlushToZeroBit) == kFlushToZeroBit);
 }
 CHECK(readFpControl() == already);
 writeFpControl(baseline);
#else
 FlushDenormalsScope scope;
 (void)scope;
#endif
 return 0;
}
