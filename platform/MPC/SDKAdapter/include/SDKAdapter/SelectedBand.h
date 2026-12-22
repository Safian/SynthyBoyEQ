#pragma once
#include <SDKAdapter/BandBinding.h>
#include <Interaction/Selection.h>
namespace synthyboy::mpc {
// Non-owning controller: caller owns and synchronizes the canonical desired bank.
// Never call from the audio thread. Selection is UI state, not DSP state.
// The focused band is the primary slot of the one canonical BandSelection;
// bind() shares the graph's model so graph, Q-Link and numeric entry agree.
class SelectedBand {
public:
 using Bank=std::array<std::optional<dsp::BandConfig>,dsp::eq_parameters::capacity>;
 using Field=plugin::BandParameter;
private:
 dsp::BandSelection own_;
 dsp::BandSelection* model_=&own_;
public:
 SelectedBand()=default;
 SelectedBand(const SelectedBand&)=delete;
 SelectedBand& operator=(const SelectedBand&)=delete;
 // Share an external selection model (caller keeps it alive). Selection held
 // by the previous model is not carried over.
 void bind(dsp::BandSelection& model) noexcept {model_=&model;}
 const dsp::BandSelection& model() const noexcept {return *model_;}
 bool select(const Bank& bank,std::size_t slot) noexcept {return model_->select(bank,slot);}
 void clear() noexcept {model_->clear();}
 std::optional<std::size_t> selected(const Bank& bank) const noexcept {
  const auto slot=model_->primary();
  return slot&&*slot<bank.size()&&bank[*slot]?slot:std::nullopt;
 }
 void reconcile(const Bank& bank) noexcept {model_->reconcile(bank);}
 std::optional<std::uint32_t> target(const Bank& bank,Field field) const noexcept {
  auto s=selected(bank);return s?plugin::ParameterRegistry::id(*s,field):std::nullopt;
 }
 std::optional<double> read(const Bank& bank,Field field,double fs) const noexcept {
  auto s=selected(bank);return s?BandBinding::read(*bank[*s],field,fs):std::nullopt;
 }
 // Capture the target ID at gesture start; subsequent selection changes cannot
 // redirect an in-flight gesture. Caller must cancel gestures on bank replacement.
 template<class Engine>
 static bool editCaptured(Engine& engine,Bank& bank,std::uint32_t target,double n,double fs) noexcept {
  return BandBinding::enqueue(engine,target,bank,n,fs);
 }
};
}
