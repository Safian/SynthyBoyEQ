#pragma once
#include <Oversampling/Oversampling.h>
#include <cmath>
namespace synthyboy::dsp {
enum class CharacterMode {Clean,Subtle,Warm};
class CharacterProcessing {
 Oversampling over_;CharacterMode mode_=CharacterMode::Clean;
 float from_=0;unsigned fade_=0;
 // Branchless odd-symmetric tanh: Pade [7/6] of tanh(z/4), then the exact quadruple-angle identity.
 static float fastTanhf(float z)noexcept{
  z=z<-8.5f?-8.5f:(z>8.5f?8.5f:z);
  const float u=0.25f*z;const float u2=u*u;
  const float t=u*(135135.f+u2*(17325.f+u2*(378.f+u2)))/(135135.f+u2*(62370.f+u2*(3150.f+28.f*u2)));
  const float s=1.f+t*t;const float p=2.f*t;
  return (2.f*p*s)/(s*s+p*p);
 }
public:
 // A change of mode moves the drive over this many input samples (23 ms at 44.1 kHz).
 static constexpr unsigned fadeLength=1024;
 static constexpr float driveOf(CharacterMode m)noexcept{return m==CharacterMode::Warm?1.2f:m==CharacterMode::Subtle?.35f:0.f;}
 CharacterMode mode()const noexcept{return mode_;}
 static bool validMode(CharacterMode m)noexcept{return m==CharacterMode::Clean||m==CharacterMode::Subtle||m==CharacterMode::Warm;}
 bool configure(CharacterMode m,unsigned ratio)noexcept {if(!validMode(m))return false;if(!over_.configure(ratio))return false;mode_=m;fade_=0;return true;}
 std::size_t latencyFor(CharacterMode m)const noexcept{return m==CharacterMode::Clean?0:over_.latency();}
 std::size_t latency()const noexcept{return latencyFor(mode_);}
 // Only audio owner changes mode, with no reset or reallocation of the oversampler. The drive starts from where it is.
 bool setModeSameLatency(CharacterMode m)noexcept{
  if(!validMode(m)||latencyFor(m)!=latency())return false;
  if(m!=mode_){from_=drive();mode_=m;fade_=fadeLength;}
  return true;
 }
 void reset()noexcept{over_.reset();fade_=0;}
 float drive()const noexcept{
  if(!fade_)return driveOf(mode_);
  const float t=1.f-float(fade_)/float(fadeLength);return from_+(driveOf(mode_)-from_)*t*t*t*(t*(6.f*t-15.f)+10.f);
 }
 // Unity slope at zero for every drive; a drive near zero is the identity.
 static double shape(double x,float drive)noexcept{if(!std::isfinite(x))return 0;return drive<1e-3f?x:static_cast<double>(fastTanhf(drive*static_cast<float>(x))/drive);}
 static double shape(double x,CharacterMode m)noexcept {if(!std::isfinite(x))return 0;if(m==CharacterMode::Clean)return x;const float drive=m==CharacterMode::Subtle?.35f:1.2f;const float invDrive=m==CharacterMode::Subtle?1.f/.35f:1.f/1.2f;return static_cast<double>(fastTanhf(drive*static_cast<float>(x))*invDrive);}
 double process(double x)noexcept {
  if(fade_){const float d=drive();--fade_;return over_.process(x,[d](double v)noexcept{return shape(v,d);});}
  if(mode_==CharacterMode::Clean)return shape(x,mode_);return over_.process(x,[this](double v)noexcept{return shape(v,mode_);});
 }
};
}
