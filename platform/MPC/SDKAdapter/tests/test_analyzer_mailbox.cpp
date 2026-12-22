#include <SDKAdapter/AnalyzerMailbox.h>
#include <thread>
#include <atomic>
#include <cstdlib>
using namespace synthyboy::mpc;
int main(){
 AnalyzerMailbox mailbox; AnalyzerFrame out{},f{};
 if(mailbox.takeLatest(out))return 1;
 for(unsigned i=1;i<=100;++i){f.sequence=i;f.valid=true;mailbox.publish(f);}
 if(!mailbox.takeLatest(out)||out.sequence!=100||!out.valid||mailbox.takeLatest(out))return 2;
 f.valid=false;mailbox.publish(f);
 if(!mailbox.takeLatest(out)||out.valid)return 3;
 std::atomic<bool> done{false};
 constexpr unsigned count=20000;
 std::thread producer([&]{
  AnalyzerFrame frame{};
  for(unsigned i=1;i<=count;++i){
   frame.sequence=i;frame.valid=true;frame.fs=48000;
   frame.pre.fill(i);frame.post.fill(-static_cast<double>(i));
   mailbox.publish(frame);
  }
  done.store(true,std::memory_order_release);
 });
 unsigned last=0;bool ok=true;
 auto check=[&]{
  if(mailbox.takeLatest(out)){
   if(out.sequence<=last||!out.valid||out.fs!=48000)ok=false;
   for(auto x:out.pre)if(x!=out.sequence)ok=false;
   for(auto x:out.post)if(x!=-static_cast<double>(out.sequence))ok=false;
   last=static_cast<unsigned>(out.sequence);
  }
 };
 while(!done.load(std::memory_order_acquire)){check();std::this_thread::yield();}
 producer.join();check();
 return ok&&last==count?EXIT_SUCCESS:EXIT_FAILURE;
}
