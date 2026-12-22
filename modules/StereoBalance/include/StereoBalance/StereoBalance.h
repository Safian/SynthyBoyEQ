#pragma once
#include <algorithm>
#include <optional>
#include <cmath>
namespace synthyboy::dsp {
inline constexpr double balanceMin=-1.,balanceMax=1.;
struct BalanceGains {double left,right;};
inline std::optional<BalanceGains> stereoBalance(double b) noexcept {if(!std::isfinite(b)||b<balanceMin||b>balanceMax)return {};return BalanceGains{1-std::max(0.,b),1+std::min(0.,b)};}
}
