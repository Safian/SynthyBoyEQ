#pragma once

#include <SpectralDynamics/ParameterContract.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>

namespace synthyboy::dsp::spectral_detail {

class GainMath {
    static constexpr int levelTableSize = 128;
    static constexpr int gainStepsPerDb = 2;
    static constexpr int gainTableLimit = 30;
    static_assert(spectral_parameters::rangeDb_min >= -gainTableLimit &&
                  spectral_parameters::rangeDb_max <= gainTableLimit);
    static_assert(spectral_parameters::thresholdDb_min >= -300.);
    static constexpr int gainTableSize = 2 * gainTableLimit * gainStepsPerDb + 1;
    static constexpr double dbPerOctave = 6.0205999132796239043;
    static constexpr double dbPerNeper = 8.6858896380650365530;
    static constexpr double nepersPerDb = 1. / dbPerNeper;

    struct LevelAnchor {
        double inverseMantissa;
        double db;
    };
    std::array<LevelAnchor, levelTableSize> level_{};
    std::array<double, gainTableSize> gain_{};

public:
    GainMath() noexcept {
        for (int i = 0; i < levelTableSize; ++i) {
            const double center = 1. + (i + .5) / levelTableSize;
            level_[i] = {1. / center, 20. * std::log10(center)};
        }
        for (int i = 0; i < gainTableSize; ++i) {
            const double db = double(i) / gainStepsPerDb - gainTableLimit;
            gain_[i] = std::pow(10., db / 20.);
        }
    }

    // The detector passes finite normal amplitudes >= 1e-15 on this path.
    double levelDb(double amplitude) const noexcept {
        static_assert(std::numeric_limits<double>::is_iec559 && sizeof(double) == sizeof(std::uint64_t));
        constexpr std::uint64_t fractionMask = (std::uint64_t{1} << 52) - 1;
        constexpr std::uint64_t one = std::uint64_t{1023} << 52;
        std::uint64_t bits;
        std::memcpy(&bits, &amplitude, sizeof(bits));
        const int exponent = static_cast<int>(bits >> 52) - 1023;
        const auto& anchor = level_[(bits & fractionMask) >> 45];
        bits = one | (bits & fractionMask);
        double mantissa;
        std::memcpy(&mantissa, &bits, sizeof(mantissa));
        const double x = mantissa * anchor.inverseMantissa - 1.;
        // The midpoint anchor bounds |x| below 1/256.
        const double log1p = x * (1. + x * (-.5 + x * (1./3. + x * (-.25 + x * (.2 - x / 6.)))));
        return exponent * dbPerOctave + anchor.db + log1p * dbPerNeper;
    }

    // The spectral contract bounds gain to +/-30 dB.
    double linearGain(double db) const noexcept {
        const double position = (db + gainTableLimit) * gainStepsPerDb;
        const int index = static_cast<int>(position);
        const double x = (position - index) * (nepersPerDb / gainStepsPerDb);
        // The half-dB anchor bounds x to [0, ln(10)/40].
        const double exp = 1. + x * (1. + x * (.5 + x * (1./6. + x * (1./24. + x * (1./120.
                         + x * (1./720. + x * (1./5040. + x / 40320.)))))));
        return gain_[index] * exp;
    }
};

inline const GainMath gainMath;

} // namespace synthyboy::dsp::spectral_detail
