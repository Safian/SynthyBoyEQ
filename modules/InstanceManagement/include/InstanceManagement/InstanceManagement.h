#pragma once
#include <array>
#include <vector>
#include <optional>
#include <string>
#include <mutex>
#include <cstdint>
#include <cmath>
#include <limits>
namespace synthyboy::dsp {
struct InstanceSpectrum {std::uint64_t id=0,sequence=0;std::string label;double sampleRate=0;std::vector<double> binsDb;};
// Explicit in-process registry. Only control/telemetry worker threads; never the audio callback.
class InstanceManagement {
 std::mutex mutex_;std::array<std::optional<InstanceSpectrum>,32> slots_{};std::uint64_t next_=1;
public:
 std::optional<std::uint64_t> open(const std::string& name){if(name.empty()||name.size()>128)return {};std::lock_guard<std::mutex> l(mutex_);if(next_==std::numeric_limits<std::uint64_t>::max())return {};for(auto& s:slots_)if(!s){s=InstanceSpectrum{next_,0,name,0,{}};return next_++;}return {};}
 bool close(std::uint64_t id){std::lock_guard<std::mutex> l(mutex_);for(auto& s:slots_)if(s&&s->id==id){s.reset();return true;}return false;}
 bool publish(std::uint64_t id,std::uint64_t seq,double fs,const std::vector<double>& bins){if(!std::isfinite(fs)||fs<=0||bins.size()<2||bins.size()>32769)return false;for(double x:bins)if(!std::isfinite(x)||std::abs(x)>300)return false;std::lock_guard<std::mutex> l(mutex_);for(auto& s:slots_)if(s&&s->id==id){if(seq<=s->sequence)return false;s->binsDb=bins;s->sampleRate=fs;s->sequence=seq;return true;}return false;}
 std::vector<InstanceSpectrum> snapshot(){std::lock_guard<std::mutex> l(mutex_);std::vector<InstanceSpectrum> out;for(const auto& s:slots_)if(s)out.push_back(*s);return out;}
};
inline std::optional<std::vector<double>> spectrumDifference(const InstanceSpectrum& a,const InstanceSpectrum& b){if(a.sequence==0||b.sequence==0||!std::isfinite(a.sampleRate)||a.sampleRate<=0||a.sampleRate!=b.sampleRate||a.binsDb.size()!=b.binsDb.size()||a.binsDb.empty())return {};std::vector<double> d(a.binsDb.size());for(std::size_t i=0;i<d.size();++i){if(!std::isfinite(a.binsDb[i])||!std::isfinite(b.binsDb[i]))return {};d[i]=a.binsDb[i]-b.binsDb[i];if(!std::isfinite(d[i]))return {};}return d;}
}
