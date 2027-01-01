#pragma once
#include <PresetManager/PresetManager.h>

namespace synthyboy::mpc {
// Control-thread operations over the canonical preset snapshot.
class EQActions {
 using Manager=plugin::PresetManager;
 using Config=plugin::PluginConfig;
 static bool occupied(const Config& s,std::size_t slot) noexcept {
  return slot<s.bands.size()&&s.bands[slot].has_value();
 }
public:
 static bool solo(Manager& m,std::size_t slot,bool enabled) noexcept {
  if(!enabled)return m.clearAudition();
  const auto& s=m.state();return occupied(s,slot)&&s.bands[slot]->enabled&&m.auditionBand(slot);
 }
};
}
