#include <EQCurveDisplay/EQCurveDisplay.h>
#include <array>
#include <cmath>
#include <cstdlib>
int main(){synthyboy::dsp::ParametricEQ e; if(!e.prepare(48000))return 1;std::array<synthyboy::mpcui::CurveSample,101> x{};if(!synthyboy::mpcui::sampleEQCurve(e,20,20000,x.data(),x.size()))return 2;if(x.front().frequencyHz!=20||x.back().frequencyHz!=20000)return 3;for(auto a:x)if(a.leftDb!=0||a.rightDb!=0)return 4;return 0;}
