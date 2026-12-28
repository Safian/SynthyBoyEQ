#pragma once
#include <Oversampling/Oversampling.h>
#include <cmath>
namespace synthyboy::dsp {
enum class CharacterMode {Clean,Subtle,Warm};
class CharacterProcessing {
 Oversampling over_;CharacterMode mode_=CharacterMode::Clean;
 // Branchless odd-symmetric tanh: Pade [7/6] of tanh(z/4), then the exact quadruple-angle identity.
 static float fastTanhf(float z)noexcept{
  z=z<-8.5f?-8.5f:(z>8.5f?8.5f:z);
  const float u=0.25f*z;const float u2=u*u;
  const float t=u*(135135.f+u2*(17325.f+u2*(378.f+u2)))/(135135.f+u2*(62370.f+u2*(3150.f+28.f*u2)));
  const float s=1.f+t*t;const float p=2.f*t;
  return (2.f*p*s)/(s*s+p*p);
 }
public:
 CharacterMode mode()const noexcept{return mode_;}
 static bool validMode(CharacterMode m)noexcept{return m==CharacterMode::Clean||m==CharacterMode::Subtle||m==CharacterMode::Warm;}
 bool configure(CharacterMode m,unsigned ratio)noexcept {if(!validMode(m))return false;if(!over_.configure(ratio))return false;mode_=m;return true;}
 std::size_t latencyFor(CharacterMode m)const noexcept{return m==CharacterMode::Clean?0:over_.latency();}
 std::size_t latency()const noexcept{return latencyFor(mode_);}
 // Only audio owner changes mode, with no reset or reallocation of the oversampler.
 bool setModeSameLatency(CharacterMode m)noexcept{if(!validMode(m)||latencyFor(m)!=latency())return false;mode_=m;return true;}
 void reset()noexcept{over_.reset();}
 static double shape(double x,CharacterMode m)noexcept {if(!std::isfinite(x))return 0;if(m==CharacterMode::Clean)return x;const float drive=m==CharacterMode::Subtle?.35f:1.2f;const float invDrive=m==CharacterMode::Subtle?1.f/.35f:1.f/1.2f;return static_cast<double>(fastTanhf(drive*static_cast<float>(x))*invDrive);}
 double process(double x)noexcept {if(mode_==CharacterMode::Clean)return shape(x,mode_);return over_.process(x,[this](double v)noexcept{return shape(v,mode_);});}
};
}
