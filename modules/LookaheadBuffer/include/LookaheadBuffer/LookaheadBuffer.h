#pragma once
#include <vector>
#include <cstddef>
namespace synthyboy::dsp {
class LookaheadBuffer {std::vector<double> ring_;std::size_t pos_=0;
public: explicit LookaheadBuffer(std::size_t samples):ring_(samples,0){} std::size_t latency()const noexcept{return ring_.size();}
 void reset() noexcept {for(auto& x:ring_)x=0;pos_=0;}
 double process(double x) noexcept {if(ring_.empty())return x;double y=ring_[pos_];ring_[pos_]=x;if(++pos_==ring_.size())pos_=0;return y;}
};
}
