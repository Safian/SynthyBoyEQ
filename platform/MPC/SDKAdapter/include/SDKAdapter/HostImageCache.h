#pragma once
// Removes the picture files that an earlier run of the MPC application left in its cache.
// The host writes every skin picture it scales to filmstrips/temp_<hex>.img under a new name at each start and removes none. Once the space is full it writes
// empty files: the controls show, the page markers stay black and the graph finds no page. Observed by the sibling project SynthyBoy (host_image_cache.h there).
// The running host reads its own files when a page opens for the first time, so only files of an ended run may go. Clocks cannot tell them apart, a list can: the
// first instance of a run notes the names it finds, and the first instance of the next run removes exactly those. Files of at most two runs stay.
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

namespace synthyboy::mpc::imagecache {
// temp_<hex>.img: the only names that are ever removed.
inline bool isPicture(const std::string& n){
 return n.size()>9&&n.size()<=64&&n.compare(0,5,"temp_")==0&&n.compare(n.size()-4,4,".img")==0
  &&n.find_first_not_of("0123456789abcdef",5)==n.size()-4;
}
// "<pid> <start time since boot>", or "" when it does not run. The pair does not come twice in one boot.
inline std::string processIdentity(long pid){
 std::ifstream f("/proc/"+std::to_string(pid)+"/stat");std::string line;
 if(!std::getline(f,line))return {};
 const auto end=line.rfind(')');                     // the name of the process may hold spaces
 if(end==std::string::npos)return {};
 std::istringstream rest(line.substr(end+1));std::string field;
 for(int n=3;n<=22;++n)if(!(rest>>field))return {};
 return std::to_string(pid)+" "+field;
}
// Returns the number of files removed, or -1 when nothing was done: no folder, no identity, or the run that wrote the list is still going.
template<class Identity>int sweep(const char* folder,const std::string& list,const std::string& self,Identity&& identity){
 if(self.empty())return -1;
 const int dir=::open(folder,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
 if(dir<0)return -1;
 DIR* entries=::fdopendir(dir);                      // owns dir from here
 if(!entries){::close(dir);return -1;}
 struct Close{DIR* d;~Close(){::closedir(d);}} close{entries};
 int removed=0;
 {
  std::ifstream old(list);std::string owner,name;
  if(std::getline(old,owner)){
   if(owner==self||identity(std::strtol(owner.c_str(),nullptr,10))==owner)return -1;
   while(std::getline(old,name))if(isPicture(name)&&::unlinkat(dir,name.c_str(),0)==0)++removed;
  }
 }
 std::string now=self+"\n";
 while(const dirent* e=::readdir(entries))if(isPicture(e->d_name))now.append(e->d_name).push_back('\n');
 // A complete list or none: written beside it, then renamed. O_EXCL after unlink follows no link somebody put there.
 const std::string fresh=list+".new";::unlink(fresh.c_str());
 const int out=::open(fresh.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
 if(out<0){::unlink(list.c_str());return removed;}
 std::size_t at=0;
 while(at<now.size()){const auto n=::write(out,now.data()+at,now.size()-at);if(n<=0)break;at+=static_cast<std::size_t>(n);}
 ::close(out);
 if(at!=now.size()||::rename(fresh.c_str(),list.c_str())!=0){::unlink(fresh.c_str());::unlink(list.c_str());}
 return removed;
}
// Only the MPC application itself: a scanner or test host that ends first would mark the files of the running application as left over.
inline bool isHost(const std::string& executable){const auto at=executable.rfind('/');return executable.substr(at==std::string::npos?0:at+1)=="MPC";}
// Once per process, from the constructor of the first instance (never the audio thread). Best effort; returns -1 when nothing was done.
inline int sweepOnce() noexcept{
#if defined(__linux__)
 static std::atomic<bool> done{false};
 if(done.exchange(true))return -1;
 try{
  char exe[256]{};
  if(::readlink("/proc/self/exe",exe,sizeof exe-1)<=0||!isHost(exe))return -1;
  for(const char* folder:{"/var/volatile/tmp/filmstrips","/var/tmp/filmstrips"}){   // XL, Key 61
   const int removed=sweep(folder,"/tmp/synthyboyeq-host-pictures.txt",processIdentity(static_cast<long>(::getpid())),processIdentity);
   if(removed>=0)return removed;
  }
 }catch(...){}
#endif
 return -1;
}
}
