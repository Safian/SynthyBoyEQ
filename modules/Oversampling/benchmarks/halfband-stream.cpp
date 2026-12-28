// Benchmark-only sparse halfband prototype. The render comparison expects the former windowed FIR of Oversampling: check out 37f1096.
#include <Oversampling/Oversampling.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
constexpr double pi=3.14159265358979323846;
constexpr unsigned sampleRate=48000;
constexpr std::array<unsigned,7> tones{3000,7000,9000,11000,13000,15000,17000};
constexpr auto taps=113;
constexpr auto center=(taps-1)/2;
constexpr auto pairs=center/2;

// Even taps are zero except at the center. Pair the symmetric odd taps
// and keep separate low-rate histories for downsampling's two phases.
class Halfband2x {
 struct History {
  std::array<double,2*center> data{};
  std::size_t next=0;
  void push(double value){
   next=next?next-1:center-1;
   data[next]=data[next+center]=value;
  }
  double operator[](std::size_t delay)const{return data[next+delay];}
 };
 History up_,even_,odd_;
 std::array<double,pairs> coefficients_{};
 double midpoint_=.5;
 double oddFilter(const History& history)const{
  double total=0;
  for(std::size_t i=0;i<coefficients_.size();++i)
   total+=coefficients_[i]*(history[i]+history[center-1-i]);
  return total;
 }
 public:
 Halfband2x(){
  double sum=midpoint_;
  for(std::size_t i=0;i<coefficients_.size();++i){
   const auto tap=2*static_cast<int>(i)+1;
   const auto offset=tap-center;
   const auto angle=2*pi*tap/(taps-1);
   const auto window=.42-.5*std::cos(angle)+.08*std::cos(2*angle);
   coefficients_[i]=window*std::sin(pi*.5*offset)/(pi*offset);
   sum+=2*coefficients_[i];
  }
  midpoint_/=sum;
  for(auto& coefficient:coefficients_)coefficient/=sum;
 }
 std::array<double,2> up(double value){
  up_.push(value);
  return {2*midpoint_*up_[pairs],2*oddFilter(up_)};
 }
 double down(double even,double odd){
  even_.push(even);
  const auto retained=midpoint_*even_[pairs]+oddFilter(odd_);
  odd_.push(odd);
  return retained;
 }
};

template<unsigned Ratio> class Halfband {
 Halfband2x outer_,inner_;
 public:
 std::size_t latency()const{return Ratio==2?center:center+center/2;}
 template<class Shape> double process(double input,Shape shape){
  auto phases=outer_.up(input);
  for(auto& phase:phases){
   if constexpr(Ratio==2)phase=shape(phase);
   else {
    const auto elevated=inner_.up(phase);
    phase=inner_.down(shape(elevated[0]),shape(elevated[1]));
   }
  }
  return outer_.down(phases[0],phases[1]);
 }
};

auto identity=[](double x)noexcept{return x;};
auto cubic=[](double x)noexcept{return x*x*x;};

template<class Kernel> bool impulse(Kernel kernel,unsigned ratio,const char* variant){
 double peak=0;
 std::size_t position=0;
 for(std::size_t i=0;i<256;++i){
  auto value=std::abs(kernel.process(i==0?1.:0.,identity));
  if(value>peak){peak=value;position=i;}
 }
 std::fprintf(stderr,"%ux %s: peak delay %zu samples, declared %zu\n",ratio,variant,position,kernel.latency());
 return peak>0&&position==kernel.latency();
}

template<unsigned Ratio> bool render(){
 if(!impulse(synthyboy::dsp::Oversampling(Ratio),Ratio,"production")||
    !impulse(Halfband<Ratio>(),Ratio,"halfband"))return false;
 for(auto tone:tones){
  synthyboy::dsp::Oversampling linearReference(Ratio),cubicReference(Ratio);
  Halfband<Ratio> linearHalfband,cubicHalfband;
  for(unsigned i=0;i<3360;++i){
   const auto time=double(i)/sampleRate;
   const auto source=.9*std::sin(2*pi*tone*time);
   const auto linear=linearReference.process(source,identity);
   const auto shaped=cubicReference.process(source,cubic);
   const auto candidateLinear=linearHalfband.process(source,identity);
   const auto candidateShaped=cubicHalfband.process(source,cubic);
   std::printf("%u,%u,%.17g,%.17g,%.17g,%.17g\n",Ratio,tone,linear,shaped,candidateLinear,candidateShaped);
  }
 }
 return true;
}

constexpr unsigned batchSize=1024;
constexpr unsigned batches=128;

template<class Kernel> void timed(Kernel kernel,unsigned ratio,const char* variant){
 std::array<double,batchSize> input{};
 for(unsigned i=0;i<input.size();++i)input[i]=.9*std::sin(2*pi*11000*i/sampleRate);
 std::array<double,batches> elapsed{};
 volatile double output=0;
 for(int batch=-16;batch<static_cast<int>(batches);++batch){
  const auto start=std::chrono::steady_clock::now();
  for(auto sample:input)output=kernel.process(sample,cubic);
  const auto end=std::chrono::steady_clock::now();
  if(batch>=0)elapsed[batch]=std::chrono::duration<double,std::nano>(end-start).count()/batchSize;
 }
 std::sort(elapsed.begin(),elapsed.end());
 std::printf("%u,%s,%.2f,%.2f,%.2f\n",ratio,variant,
             (elapsed[63]+elapsed[64])*.5,elapsed[126],elapsed.back());
 (void)output;
}

template<unsigned Ratio> void compare(){
 timed(synthyboy::dsp::Oversampling(Ratio),Ratio,"production");
 timed(Halfband<Ratio>(),Ratio,"halfband");
 timed(Halfband<Ratio>(),Ratio,"halfband");
 timed(synthyboy::dsp::Oversampling(Ratio),Ratio,"production");
}
}

int main(int argc,char** argv){
 if(argc==2&&std::strcmp(argv[1],"--render")==0)return render<2>()&&render<4>()?0:1;
 if(argc==2&&std::strcmp(argv[1],"--measure")==0){
  std::puts("factor,variant,median_ns_per_sample,p99_ns_per_sample,max_ns_per_sample");
  compare<2>();
  compare<4>();
  return 0;
 }
 std::fprintf(stderr,"Usage: %s --render | --measure\n",argv[0]);
 return 2;
}
