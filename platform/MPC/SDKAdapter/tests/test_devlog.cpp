// DevLog: a line is written, the file rotates once at the cap, the audio-thread ring drains, and the macros compile out when the option is off.
#include <SDKAdapter/DevLog.h>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <unistd.h>
#if SYNTHYBOYEQ_DEV_LOG
static std::string slurp(const std::string& p){std::ifstream f(p);std::stringstream s;s<<f.rdbuf();return s.str();}
static void localWrapper(int sig){_exit(128+sig);}
int main(){
 const std::string path="/tmp/synthyboyeq-test-"+std::to_string(getpid())+".log";
 ::unlink(path.c_str());::unlink((path+".1").c_str());
 synthyboy::devlog::open(path.c_str(),2048);
 SBEQ_LOG(Info,"hello %d",42);
 SBEQ_THREAD_INIT();SBEQ_STACK("test site");SBEQ_ONCE_LOG(Info,"once marker");SBEQ_ONCE_RT("rt once",1,2);
 { SBEQ_CALLBACK("test callback"); }
 if(slurp(path).find("hello 42")==std::string::npos){std::puts("no line written");return 1;}
 { const std::string t=slurp(path);if(t.find("thread init stack")==std::string::npos||t.find("stack test site remaining=")==std::string::npos||t.find("callback exit test callback")==std::string::npos||t.find("once marker")==std::string::npos){std::puts("thread diagnostics missing");return 1;} }
 SBEQ_RT("rt event",7,8);SBEQ_COUNT(ParamChanges);SBEQ_TICK();
 if(slurp(path).find("rt rt event a=7 b=8")==std::string::npos){std::puts("rt ring not drained");return 1;}
 // Load-thread marker, handler check line, per-thread alternate stack released at thread end, previous handlers restored at unload.
 SBEQ_LOAD_THREAD_MARK();
 bool other=true;std::thread([&]{SBEQ_THREAD_INIT();other=SBEQ_IS_LOAD_THREAD();}).join();
 if(!SBEQ_IS_LOAD_THREAD()||other){std::puts("load thread marker wrong");return 1;}
 struct sigaction before{};sigaction(SIGSEGV,nullptr,&before);
 synthyboy::devlog::installCrashHook();SBEQ_HOOK_CHECK("test");
 if(slurp(path).find("crash hook check (test): SIGSEGV handler is ours")==std::string::npos){std::puts("hook check missing");return 1;}
 // Exercise a different handler address in the same loaded image, without SA_SIGINFO.
 struct sigaction action{};sigemptyset(&action.sa_mask);
 // A libc function has the right signature and belongs to a different
 // image. Classify its address without installing or invoking it.
 action.sa_handler=&_exit;
 Dl_info module{};const void* fn=nullptr;
 if(synthyboy::devlog::ownsCrashHook(action,fn,module)||!module.dli_fname)return 1;
 action.sa_handler=SIG_DFL;
 if(sigaction(SIGSEGV,&action,nullptr)!=0)return 1;
 SBEQ_HOOK_CHECK("default");
 if(slurp(path).find("crash hook check (default): SIGSEGV handler was REPLACED")==std::string::npos)return 1;
 action.sa_handler=&localWrapper;action.sa_flags=SA_RESTART;
 if(sigaction(SIGSEGV,&action,nullptr)!=0)return 1;
 SBEQ_HOOK_CHECK("wrapper");
 if(slurp(path).find("crash hook check (wrapper): SIGSEGV handler is ours")==std::string::npos)return 1;
 SBEQ_LOG_CLOSE();
 struct sigaction after{};sigaction(SIGSEGV,nullptr,&after);
 if(after.sa_handler!=before.sa_handler||after.sa_flags!=before.sa_flags){std::puts("previous handler not restored");return 1;}
 for(int i=0;i<200;++i)SBEQ_LOG(Info,"filler line number %d to pass the cap",i);
 if(access((path+".1").c_str(),F_OK)!=0){std::puts("no rotation");return 1;}
 if(slurp(path).size()>2048){std::puts("cap exceeded");return 1;}
 ::unlink(path.c_str());::unlink((path+".1").c_str());
 return 0;
}
#else
static int sideEffects=0;
static int touch(){return ++sideEffects;}
int main(){
 SBEQ_LOG_OPEN();SBEQ_LOG(Info,"x %d",touch());SBEQ_RT("x",touch(),0);SBEQ_COUNT(ParamChanges);SBEQ_TICK();
 return sideEffects==0?0:1;   // arguments are not evaluated when compiled out
}
#endif
