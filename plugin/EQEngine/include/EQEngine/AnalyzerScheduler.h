#pragma once
#include <EQEngine/AnalyzerWorker.h>
#include <atomic>
#include <chrono>
#include <functional>
#include <thread>
#include <utility>

namespace synthyboy::plugin {
// Host/control-thread lifecycle; exactly one consumer of the source. The source
// must outlive the scheduler and may not be reset/replaced until stop() joins.
// A callback runs on the consumer; it must not block indefinitely, call start/stop
// or retain borrowed frame pointers. Use a separate publication queue for UI data.
class AnalyzerScheduler {
 AnalyzerWorker worker_;
 std::thread thread_;
 std::atomic<bool> stopRequested_{false},failed_{false};
public:
 using Callback=std::function<void(std::uint64_t,const double*,const double*,std::size_t)>;
 AnalyzerScheduler(std::size_t fft,std::size_t hop,AnalyzerSource source,dsp::WindowFunction window=dsp::WindowFunction::Hann):worker_(fft,hop,source,window){}
 ~AnalyzerScheduler(){stop();}
 AnalyzerScheduler(const AnalyzerScheduler&)=delete;
 AnalyzerScheduler& operator=(const AnalyzerScheduler&)=delete;
 bool configureStopped(AnalyzerSource source,double fs,double smoothingMs)noexcept{
  if(thread_.joinable()||!worker_.configureDisplay(fs,smoothingMs))return false;
  worker_.select(source);return true;
 }
 template<class Source> bool start(Source& source,std::size_t packetBudget,std::chrono::milliseconds cadence,Callback callback){
  if(thread_.joinable()||!callback||packetBudget==0||packetBudget>32||cadence.count()<1||cadence.count()>100)return false;
  stopRequested_.store(false,std::memory_order_relaxed);failed_.store(false,std::memory_order_relaxed);worker_.reset();
  try {thread_=std::thread([this,&source,packetBudget,cadence,cb=std::move(callback)]() mutable {
   try {
    while(!stopRequested_.load(std::memory_order_acquire)){
     worker_.drain(source,packetBudget,[&](std::uint64_t end,const double* amplitude,const double* power,std::size_t bins){if(!stopRequested_.load(std::memory_order_acquire))cb(end,amplitude,power,bins);});
     std::this_thread::sleep_for(cadence);
    }
   }catch(...){failed_.store(true,std::memory_order_release);}
  });}catch(...){failed_.store(true,std::memory_order_release);return false;}
  return true;
 }
 void stop()noexcept{stopRequested_.store(true,std::memory_order_release);if(thread_.joinable())thread_.join();}
 bool failed()const noexcept{return failed_.load(std::memory_order_acquire);}
};
}
