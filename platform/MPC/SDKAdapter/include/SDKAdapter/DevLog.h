// Development-time log of the MPC plugin: SBEQ_LOG (any non-audio thread), SBEQ_RT / SBEQ_COUNT (audio thread), SBEQ_TICK (control worker).
// Compiled to nothing when SYNTHYBOYEQ_DEV_LOG is 0 (CMake option SYNTHYBOYEQ_DEV_LOG, default ON while the plugin is in development).
// File: /tmp/synthyboyeq.log (the sibling SynthyBoy shell kit/log.h also logs under /tmp), or the path in the environment variable SYNTHYBOYEQ_LOG.
// Line: "<ms since load> <level> <thread tag> <text>". Capped at kMaxBytes, then renamed once to <path>.1. Every line is one write(2) (no buffering to lose on a crash).
// Audio thread: never SBEQ_LOG. SBEQ_RT stores a static string plus two integers in a fixed lock-free ring (no allocation, no lock, no syscall);
// SBEQ_COUNT bumps a relaxed atomic; SBEQ_TICK (called from the control worker) drains the ring and writes the 1 s heartbeat with counter deltas.
// Crash hook (SA_ONSTACK; every plugin thread calls SBEQ_THREAD_INIT() for its 64 KB sigaltstack, released when the thread ends; SBEQ_STACK / SBEQ_STACK_RT log the remaining stack): SIGSEGV/SIGBUS/SIGABRT/SIGILL/SIGFPE write "CRASH sig=N addr=0x..." and a backtrace with async-signal-safe calls only, restore
// the previous handler and re-raise, so the host's own handler still runs. The module is stripped on the device: use the "module base" line with the raw addresses.
#pragma once
#ifndef SYNTHYBOYEQ_DEV_LOG
#define SYNTHYBOYEQ_DEV_LOG 0
#endif
#if SYNTHYBOYEQ_DEV_LOG
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cstring>
#include <mutex>
#include <string>
#include <dlfcn.h>
#include <execinfo.h>
#include <fcntl.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>

namespace synthyboy::devlog {
enum Level{Error=0,Warn=1,Info=2,Debug=3};
enum Counter{ParamChanges,FormatFailures,ProcessCalls,ProcessFallbacks,CounterCount};

struct Slot{std::atomic<std::uint64_t> seq{0};const char* text=nullptr;std::int64_t a=0,b=0;};
struct State{
 std::mutex mutex;
 std::atomic<int> fd{-1};
 std::atomic<bool> crashHandlersInstalled{false};
 std::string path;
 std::size_t cap=512*1024;
 std::size_t bytes=0;
 std::chrono::steady_clock::time_point start=std::chrono::steady_clock::now();
 static constexpr std::size_t ringSize=256;
 Slot ring[ringSize];
 std::atomic<std::uint64_t> head{0},tail{0},dropped{0};
 std::atomic<std::uint64_t> counters[CounterCount]{};
 std::uint64_t lastCounters[CounterCount]{};
 std::chrono::steady_clock::time_point lastBeat=std::chrono::steady_clock::now();
 struct sigaction previous[8]{};
 int signals[5]={SIGSEGV,SIGBUS,SIGABRT,SIGILL,SIGFPE};
 char loadTag[12]={};   // thread tag of the thread that ran the library constructor (dlopen)
};
inline State& state(){static State s;return s;}
inline long msSinceLoad(){return long(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-state().start).count());}
inline const char* levelName(int l){static const char* n[]={"ERR ","WARN","INFO","DBG "};return n[l<0?0:l>3?3:l];}
// Short stable tag per thread (T1, T2, ... in order of first use); allocation-free after the first call of a thread.
inline const char* threadTag(){
 static std::atomic<int> next{1};
 thread_local char tag[12]={};
 if(!tag[0])std::snprintf(tag,sizeof tag,"T%d",next.fetch_add(1));
 return tag;
}
inline void openFile(State& s){   // mutex held
 const int fd=::open(s.path.c_str(),O_WRONLY|O_CREAT|O_APPEND|O_CLOEXEC|O_NOFOLLOW,0644);
 struct stat st{};
 s.bytes=(fd>=0&&::fstat(fd,&st)==0&&S_ISREG(st.st_mode))?std::size_t(st.st_size):0;
 s.fd.store(fd,std::memory_order_release);
}
inline void writeRaw(State& s,const char* data,std::size_t n){   // mutex held
 if(s.fd.load()<0)return;
 if(s.bytes+n>s.cap){
  ::close(s.fd.load());
  const std::string old=s.path+".1";
  std::rename(s.path.c_str(),old.c_str());
  ::unlink(s.path.c_str());
  openFile(s);
  if(s.fd.load()<0)return;
 }
 const auto w=::write(s.fd.load(),data,n);
 if(w>0)s.bytes+=std::size_t(w);
}
// Opens the log (once per path), installs the crash hook (once per process). Path: argument, else SYNTHYBOYEQ_LOG, else /tmp/synthyboyeq.log.
inline void crashHandler(int sig,siginfo_t* info,void* ctx);
inline void checkCrashHook(const char* where);
inline void open(const char* path=nullptr,std::size_t cap=512*1024){
 auto& s=state();
 {
  std::lock_guard<std::mutex> lock(s.mutex);
  const char* env=std::getenv("SYNTHYBOYEQ_LOG");
  const std::string want=path&&*path?path:(env&&*env?env:"/tmp/synthyboyeq.log");
  if(s.fd.load()>=0&&s.path==want&&s.cap==cap)return;
  if(s.fd.load()>=0)::close(s.fd.load());
  s.path=want;s.cap=cap;openFile(s);
 }
}
inline void write(int level,const char* fmt,...) __attribute__((format(printf,2,3)));
inline void write(int level,const char* fmt,...){
 auto& s=state();
 char line[512];
 int n=std::snprintf(line,sizeof line,"%ld %s %s ",msSinceLoad(),levelName(level),threadTag());
 if(n<0)return;
 va_list ap;va_start(ap,fmt);
 const int m=std::vsnprintf(line+n,sizeof line-std::size_t(n)-1,fmt,ap);
 va_end(ap);
 if(m<0)return;
 n=std::min<int>(n+m,int(sizeof line)-2);
 line[n++]='\n';
 std::lock_guard<std::mutex> lock(s.mutex);
 writeRaw(s,line,std::size_t(n));
}
// Audio thread: lock-free, allocation-free, no syscall. `text` must be a string literal (or otherwise outlive the process).
inline void rt(const char* text,std::int64_t a=0,std::int64_t b=0) noexcept{
 auto& s=state();
 std::uint64_t h=s.head.load(std::memory_order_relaxed);
 for(;;){
  if(h-s.tail.load(std::memory_order_acquire)>=State::ringSize){s.dropped.fetch_add(1,std::memory_order_relaxed);return;}
  if(s.head.compare_exchange_weak(h,h+1,std::memory_order_acq_rel))break;
 }
 Slot& slot=s.ring[h%State::ringSize];
 slot.text=text;slot.a=a;slot.b=b;
 slot.seq.store(h+1,std::memory_order_release);
}
inline void count(Counter c) noexcept{state().counters[c].fetch_add(1,std::memory_order_relaxed);}
// Control worker (any non-audio thread, one at a time per process is enough; extra callers only skip): drain the ring, heartbeat once per second.
inline void tick(){
 auto& s=state();
 if(s.fd.load(std::memory_order_acquire)<0)return;
 std::uint64_t t=s.tail.load(std::memory_order_relaxed);
 for(;;){
  Slot& slot=s.ring[t%State::ringSize];
  if(slot.seq.load(std::memory_order_acquire)!=t+1)break;
  write(Info,"rt %s a=%lld b=%lld",slot.text?slot.text:"?",(long long)slot.a,(long long)slot.b);
  s.tail.store(++t,std::memory_order_release);
 }
 const auto now=std::chrono::steady_clock::now();
 if(now-s.lastBeat<std::chrono::seconds(1))return;
 s.lastBeat=now;
 std::uint64_t c[CounterCount];
 for(int i=0;i<CounterCount;++i){c[i]=s.counters[i].load(std::memory_order_relaxed);}
 checkCrashHook("heartbeat");
 write(Info,"heartbeat params=%llu(+%llu) process=%llu(+%llu) fallback=%llu(+%llu) formatFail=%llu rtDropped=%llu",
  (unsigned long long)c[ParamChanges],(unsigned long long)(c[ParamChanges]-s.lastCounters[ParamChanges]),
  (unsigned long long)c[ProcessCalls],(unsigned long long)(c[ProcessCalls]-s.lastCounters[ProcessCalls]),
  (unsigned long long)c[ProcessFallbacks],(unsigned long long)(c[ProcessFallbacks]-s.lastCounters[ProcessFallbacks]),
  (unsigned long long)c[FormatFailures],(unsigned long long)s.dropped.load(std::memory_order_relaxed));
 for(int i=0;i<CounterCount;++i)s.lastCounters[i]=c[i];
}
inline void markLoadThread(){std::snprintf(state().loadTag,sizeof state().loadTag,"%s",threadTag());}
inline bool isLoadThread(){return std::strcmp(state().loadTag,threadTag())==0;}
inline const char* loadThreadTag(){return state().loadTag;}
inline void crashHandler(int sig,siginfo_t* info,void* ctx);
// A host wrapper in this image can use the one-argument signal ABI.
// Compare loaded images, since two plugin copies can share a filename.
inline bool ownsCrashHook(const struct sigaction& cur,const void*& fn,Dl_info& info){
 const bool detailed=cur.sa_flags&SA_SIGINFO;
 fn=detailed?reinterpret_cast<const void*>(cur.sa_sigaction):reinterpret_cast<const void*>(cur.sa_handler);
 if(!detailed&&(cur.sa_handler==SIG_DFL||cur.sa_handler==SIG_IGN))return false;
 const bool resolved=fn&&dladdr(fn,&info);
 if(detailed&&cur.sa_sigaction==&crashHandler)return true;
 Dl_info own{};
 return resolved&&dladdr(reinterpret_cast<const void*>(&crashHandler),&own)&&info.dli_fbase==own.dli_fbase;
}
// Logs whether the SIGSEGV handler in force is still ours (the host or another library may have replaced it).
inline void checkCrashHook(const char* where){
 struct sigaction cur{};
 if(sigaction(SIGSEGV,nullptr,&cur)!=0){write(Warn,"crash hook check (%s): sigaction failed",where);return;}
 Dl_info info{};
 const void* fn=nullptr;
 const bool ours=ownsCrashHook(cur,fn,info);
 write(ours?Info:Warn,"crash hook check (%s): SIGSEGV handler %s current=%p module=%s flags=0x%x",where,ours?"is ours":"was REPLACED",fn,info.dli_fname?info.dli_fname:"?",unsigned(cur.sa_flags));
}
inline void logModuleBase(){
 Dl_info info{};
 if(dladdr(reinterpret_cast<void*>(&logModuleBase),&info))write(Info,"module base=%p path=%s",info.dli_fbase,info.dli_fname?info.dli_fname:"?");
}

// Per-thread diagnostics (thread_local, allocation-free after a thread's first call): alternate signal stack so the crash hook also runs
// after a stack overflow, the thread's stack bounds, and a remaining-stack probe per call site.
struct ThreadDiag{
 bool init=false;
 std::uintptr_t low=0;std::size_t size=0;bool bounds=false;
 void* altBase=nullptr;
 static constexpr std::size_t altSize=64*1024;
 struct Site{const char* name=nullptr;bool low=false;};
 Site sites[8];int siteCount=0;
 // Thread end: give the alternate stack back (it was leaked once per thread before). Only a stack this module created is released.
 ~ThreadDiag(){
  if(!altBase)return;
  stack_t cur{};
  if(sigaltstack(nullptr,&cur)==0&&cur.ss_sp==altBase){stack_t off{};off.ss_flags=SS_DISABLE;sigaltstack(&off,nullptr);}
  munmap(altBase,altSize);altBase=nullptr;
 }
};
inline ThreadDiag& threadDiag(){thread_local ThreadDiag d;return d;}
inline bool stackBounds(std::uintptr_t& low,std::size_t& size){
#if defined(__linux__)
 pthread_attr_t a;
 if(pthread_getattr_np(pthread_self(),&a)!=0)return false;
 void* addr=nullptr;std::size_t sz=0;
 const int r=pthread_attr_getstack(&a,&addr,&sz);
 pthread_attr_destroy(&a);
 if(r!=0)return false;
 low=reinterpret_cast<std::uintptr_t>(addr);size=sz;return true;
#elif defined(__APPLE__)
 const auto self=pthread_self();
 size=pthread_get_stacksize_np(self);
 low=reinterpret_cast<std::uintptr_t>(pthread_get_stackaddr_np(self))-size;return true;
#else
 (void)low;(void)size;return false;
#endif
}
// Once per thread: registers a 64 KB sigaltstack (mmap) unless the thread already has one, logs the stack bounds. The first call allocates; accepted and logged.
inline void threadInit(){
 ThreadDiag& d=threadDiag();
 if(d.init)return;
 d.init=true;
 d.bounds=stackBounds(d.low,d.size);
 stack_t old{};
 const bool had=sigaltstack(nullptr,&old)==0&&!(old.ss_flags&SS_DISABLE)&&old.ss_sp;
 if(had){
  write(Info,"thread init stack low=0x%llx size=%zu (%s) altstack=existing sp=%p size=%zu",(unsigned long long)d.low,d.size,d.bounds?"ok":"unknown",old.ss_sp,std::size_t(old.ss_size));
  return;
 }

 constexpr std::size_t altSize=ThreadDiag::altSize;
 void* mem=mmap(nullptr,altSize,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
 bool ok=false;
 if(mem!=MAP_FAILED){
  stack_t ss{};ss.ss_sp=mem;ss.ss_size=altSize;ss.ss_flags=0;
  ok=sigaltstack(&ss,nullptr)==0;
  if(ok)d.altBase=mem;else munmap(mem,altSize);
 }
 write(Info,"thread init stack low=0x%llx size=%zu (%s) altstack=%s sp=%p size=%zu",(unsigned long long)d.low,d.size,d.bounds?"ok":"unknown",ok?"new":"FAILED",d.altBase,ok?altSize:std::size_t(0));
}
inline long stackRemaining(const void* frame){
 ThreadDiag& d=threadDiag();
 return d.bounds?long(reinterpret_cast<std::uintptr_t>(frame))-long(d.low):-1;
}
// Logs the remaining stack once per call site and thread, and once more when it drops below 128 KB. `where` must be a string literal.
inline void stackProbe(const char* where,const void* frame){
 ThreadDiag& d=threadDiag();
 if(!d.init)threadInit();
 const long rem=stackRemaining(frame);
 ThreadDiag::Site* site=nullptr;
 for(int i=0;i<d.siteCount;++i)if(d.sites[i].name==where){site=&d.sites[i];break;}
 if(!site){
  if(d.siteCount>=8)return;
  site=&d.sites[d.siteCount++];site->name=where;
  write(Info,"stack %s remaining=%ld of %zu",where,rem,d.size);
  if(rem>=0&&rem<128*1024){site->low=true;write(Warn,"stack %s LOW remaining=%ld",where,rem);}
  return;
 }
 if(!site->low&&rem>=0&&rem<128*1024){site->low=true;write(Warn,"stack %s LOW remaining=%ld",where,rem);}
}
// Audio-thread variant: no log call; the text goes through the ring. The first call of the thread does the one-time init (allocation accepted).
inline void stackProbeRt(const char* text,const void* frame) noexcept{
 ThreadDiag& d=threadDiag();
 if(!d.init)threadInit();
 const long rem=stackRemaining(frame);
 ThreadDiag::Site* site=nullptr;
 for(int i=0;i<d.siteCount;++i)if(d.sites[i].name==text){site=&d.sites[i];break;}
 if(!site){if(d.siteCount>=8)return;site=&d.sites[d.siteCount++];site->name=text;rt(text,rem,std::int64_t(d.size));return;}
 if(!site->low&&rem>=0&&rem<128*1024){site->low=true;rt(text,rem,-1);}
}
// RAII: first entry of a callback logs "enter"/"exit" once; every entry makes sure the thread has its alternate stack and probes the stack.
struct CallbackOnce{
 const char* name;bool on;
 CallbackOnce(const char* n,std::atomic<bool>& flag,const void* frame):name(n),on(!flag.load(std::memory_order_relaxed)&&!flag.exchange(true)){
  stackProbe(n,frame);
  if(on)write(Info,"callback enter %s",name);
 }
 ~CallbackOnce(){if(on)write(Info,"callback exit %s",name);}
};

inline void logPreviousHandler(int sig,const struct sigaction& old){
 char what[160];
 if(old.sa_flags&SA_SIGINFO){
  Dl_info info{};
  const bool found=old.sa_sigaction&&dladdr(reinterpret_cast<void*>(old.sa_sigaction),&info)&&info.dli_fname;
  std::snprintf(what,sizeof what,"handler=%p module=%s flags=0x%x onstack=%d",reinterpret_cast<void*>(old.sa_sigaction),found?info.dli_fname:"?",unsigned(old.sa_flags),(old.sa_flags&SA_ONSTACK)?1:0);
 }else if(old.sa_handler==SIG_DFL)std::snprintf(what,sizeof what,"SIG_DFL");
 else if(old.sa_handler==SIG_IGN)std::snprintf(what,sizeof what,"SIG_IGN");
 else{
  Dl_info info{};
  const bool found=dladdr(reinterpret_cast<void*>(old.sa_handler),&info)&&info.dli_fname;
  std::snprintf(what,sizeof what,"handler=%p (plain) module=%s flags=0x%x onstack=%d",reinterpret_cast<void*>(old.sa_handler),found?info.dli_fname:"?",unsigned(old.sa_flags),(old.sa_flags&SA_ONSTACK)?1:0);
 }
 write(Info,"crash hook: previous handler for signal %d: %s",sig,what);
}
// Once per process: logs RLIMIT_STACK, installs the handlers on the alternate stack (SA_ONSTACK), logs which handlers were there before, gives the calling thread its alternate stack.
inline void installCrashHook(){
 auto& s=state();
 if(s.crashHandlersInstalled.exchange(true))return;
 struct rlimit rl{};
 if(getrlimit(RLIMIT_STACK,&rl)==0)write(Info,"rlimit stack cur=%lld max=%lld (-1 = unlimited)",rl.rlim_cur==RLIM_INFINITY?-1LL:(long long)rl.rlim_cur,rl.rlim_max==RLIM_INFINITY?-1LL:(long long)rl.rlim_max);
 void* warm[4];(void)backtrace(warm,4);   // loads libgcc now, so the handler needs no dlopen/malloc later
 threadInit();
 struct sigaction sa{};
 sa.sa_sigaction=&crashHandler;sa.sa_flags=SA_SIGINFO|SA_NODEFER|SA_ONSTACK;sigemptyset(&sa.sa_mask);
 for(int i=0;i<5;++i){
  sigaction(s.signals[i],&sa,&s.previous[i]);
  logPreviousHandler(s.signals[i],s.previous[i]);
 }
}
// Library unload: put the previous handlers back where ours is still the one in force, so no signal reaches code that is about to be unmapped.
inline void uninstallCrashHook(){
 auto& s=state();
 if(!s.crashHandlersInstalled.exchange(false))return;
 for(int i=0;i<5;++i){
  struct sigaction cur{};
  Dl_info info{};
  const void* fn=nullptr;
  if(sigaction(s.signals[i],nullptr,&cur)==0&&ownsCrashHook(cur,fn,info))sigaction(s.signals[i],&s.previous[i],nullptr);
  else write(Warn,"crash hook: handler for signal %d is not ours at unload, left as it is",s.signals[i]);
 }
}

// Async-signal-safe helpers: no stdio, no allocation, no locks.
inline void sigPut(int fd,const char* text){if(fd>=0)(void)!::write(fd,text,std::strlen(text));}
inline void sigHex(int fd,std::uintptr_t v){
 char buf[2+sizeof v*2+1];int n=0;buf[n++]='0';buf[n++]='x';
 bool started=false;
 for(int shift=int(sizeof v*8)-4;shift>=0;shift-=4){
  const unsigned d=unsigned((v>>shift)&0xF);
  if(d||started||shift==0){buf[n++]="0123456789abcdef"[d];started=true;}
 }
 buf[n]=0;sigPut(fd,buf);
}
inline void sigDec(int fd,long v){
 char buf[24];int n=0;char rev[24];int r=0;
 if(v<0){buf[n++]='-';v=-v;}
 if(v==0)rev[r++]='0';
 while(v>0&&r<22){rev[r++]=char('0'+v%10);v/=10;}
 while(r>0)buf[n++]=rev[--r];
 buf[n]=0;sigPut(fd,buf);
}
inline void crashHandler(int sig,siginfo_t* info,void*){
 auto& s=state();
 const int fd=s.fd.load(std::memory_order_relaxed);
 sigPut(fd,"CRASH sig=");sigDec(fd,sig);
 sigPut(fd," addr=");sigHex(fd,reinterpret_cast<std::uintptr_t>(info?info->si_addr:nullptr));
 sigPut(fd," code=");sigDec(fd,info?info->si_code:0);
 sigPut(fd," thread=");sigPut(fd,threadTag());
 sigPut(fd,"\nundrained rt ring (audio-thread trail, oldest first):\n");
 {
  const std::uint64_t head=s.head.load(std::memory_order_relaxed);
  std::uint64_t t=s.tail.load(std::memory_order_relaxed);
  if(head-t>State::ringSize)t=head-State::ringSize;
  for(;t<head;++t){
   Slot& slot=s.ring[t%State::ringSize];
   if(slot.seq.load(std::memory_order_acquire)!=t+1)continue;
   sigPut(fd,"rt ");sigPut(fd,slot.text?slot.text:"?");sigPut(fd," a=");sigDec(fd,long(slot.a));sigPut(fd," b=");sigDec(fd,long(slot.b));sigPut(fd,"\n");
  }
  sigPut(fd,"rt dropped=");sigDec(fd,long(s.dropped.load(std::memory_order_relaxed)));sigPut(fd,"\n");
 }
 sigPut(fd,"backtrace (raw addresses; subtract module base):\n");
 if(fd>=0){void* frames[40];const int n=backtrace(frames,40);backtrace_symbols_fd(frames,n,fd);}
 sigPut(fd,"END CRASH\n");
 for(int i=0;i<5;++i)if(s.signals[i]==sig)sigaction(sig,&s.previous[i],nullptr);   // previous handler (the host's, or the default)
 sigset_t set;sigemptyset(&set);sigaddset(&set,sig);pthread_sigmask(SIG_UNBLOCK,&set,nullptr);
 raise(sig);
}
}  // namespace synthyboy::devlog

#define SBEQ_LOG_OPEN() do{::synthyboy::devlog::open();::synthyboy::devlog::installCrashHook();}while(0)
#define SBEQ_LOG(level,...) ::synthyboy::devlog::write(::synthyboy::devlog::level,__VA_ARGS__)
#define SBEQ_LOG_MODULE_BASE() ::synthyboy::devlog::logModuleBase()
#define SBEQ_LOAD_THREAD_MARK() ::synthyboy::devlog::markLoadThread()
#define SBEQ_IS_LOAD_THREAD() ::synthyboy::devlog::isLoadThread()
#define SBEQ_LOAD_THREAD_TAG() ::synthyboy::devlog::loadThreadTag()
#define SBEQ_HOOK_CHECK(where) ::synthyboy::devlog::checkCrashHook(where)
#define SBEQ_LOG_CLOSE() ::synthyboy::devlog::uninstallCrashHook()
#define SBEQ_RT(text,a,b) ::synthyboy::devlog::rt(text,std::int64_t(a),std::int64_t(b))
#define SBEQ_COUNT(c) ::synthyboy::devlog::count(::synthyboy::devlog::c)
#define SBEQ_TICK() ::synthyboy::devlog::tick()
#define SBEQ_THREAD_INIT() ::synthyboy::devlog::threadInit()
#define SBEQ_STACK(where) ::synthyboy::devlog::stackProbe(where,__builtin_frame_address(0))
#define SBEQ_STACK_RT(text) ::synthyboy::devlog::stackProbeRt(text,__builtin_frame_address(0))
#define SBEQ_CAT2_(a,b) a##b
#define SBEQ_CAT_(a,b) SBEQ_CAT2_(a,b)
// First entry of a function/callback: thread init + stack probe every time, enter/exit lines only on the very first call.
#define SBEQ_CALLBACK(name) static std::atomic<bool> SBEQ_CAT_(sbeqOnce_,__LINE__){false};::synthyboy::devlog::CallbackOnce SBEQ_CAT_(sbeqScope_,__LINE__)(name,SBEQ_CAT_(sbeqOnce_,__LINE__),__builtin_frame_address(0))
#define SBEQ_ONCE_LOG(level,...) do{static std::atomic<bool> o_{false};if(!o_.load(std::memory_order_relaxed)&&!o_.exchange(true))SBEQ_LOG(level,__VA_ARGS__);}while(0)
#define SBEQ_ONCE_RT(text,a,b) do{static std::atomic<bool> o_{false};if(!o_.load(std::memory_order_relaxed)&&!o_.exchange(true))SBEQ_RT(text,a,b);}while(0)
#define SBEQ_FIRST(counter,n,level,...) do{if((counter)<(n)){++(counter);SBEQ_LOG(level,__VA_ARGS__);}}while(0)
#else
#define SBEQ_LOG_OPEN() ((void)0)
#define SBEQ_LOG(level,...) ((void)0)
#define SBEQ_LOG_MODULE_BASE() ((void)0)
#define SBEQ_LOAD_THREAD_MARK() ((void)0)
#define SBEQ_IS_LOAD_THREAD() false
#define SBEQ_LOAD_THREAD_TAG() ""
#define SBEQ_HOOK_CHECK(where) ((void)0)
#define SBEQ_LOG_CLOSE() ((void)0)
#define SBEQ_RT(text,a,b) ((void)0)
#define SBEQ_COUNT(c) ((void)0)
#define SBEQ_TICK() ((void)0)
#define SBEQ_THREAD_INIT() ((void)0)
#define SBEQ_STACK(where) ((void)0)
#define SBEQ_STACK_RT(text) ((void)0)
#define SBEQ_CALLBACK(name) ((void)0)
#define SBEQ_ONCE_LOG(level,...) ((void)0)
#define SBEQ_ONCE_RT(text,a,b) ((void)0)
#define SBEQ_FIRST(counter,n,level,...) ((void)0)
#endif
