#include <EQMatch/FileCapture.h>
#include <EQMatch/WavCapture.h>
#include <array>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <csignal>
#include <fcntl.h>
#include <fstream>
#include <poll.h>
#include <spawn.h>
#include <string_view>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;
namespace synthyboy::dsp {
namespace {
using Clock=std::chrono::steady_clock;
struct Fd {
 int fd=-1;explicit Fd(int value=-1):fd(value){}~Fd(){close();}Fd(const Fd&)=delete;Fd& operator=(const Fd&)=delete;
 void close()noexcept{if(fd>=0){::close(fd);fd=-1;}}
 bool protect()noexcept{if(fd<3){const int replacement=fcntl(fd,F_DUPFD_CLOEXEC,3);if(replacement<0)return false;::close(fd);fd=replacement;return true;}return fcntl(fd,F_SETFD,FD_CLOEXEC)==0;}
};
struct SpawnActions {
 posix_spawn_file_actions_t actions{};bool initialized=posix_spawn_file_actions_init(&actions)==0;
 ~SpawnActions(){if(initialized)posix_spawn_file_actions_destroy(&actions);}
};
struct Child {
 pid_t pid=-1;
 // A process which was reaped (including ECHILD) is never signalled.
 int wait(int& status,int options)noexcept{if(pid<0)return -1;pid_t result;do{result=waitpid(pid,&status,options);}while(result<0&&errno==EINTR);if(result==pid){pid=-1;return 1;}if(result<0){if(errno==ECHILD)pid=-1;return -1;}return 0;}
 ~Child(){if(pid<0)return;int status=0;if(wait(status,WNOHANG)==0){::kill(pid,SIGKILL);wait(status,0);}}
};
int waitMs(Clock::time_point deadline)noexcept {const auto left=std::chrono::duration_cast<std::chrono::milliseconds>(deadline-Clock::now()).count();return static_cast<int>(std::clamp<long long>(left,0,50));}
// argv only, no shell, no network/playlist protocols. The caller must own child
// reaping in this optional host backend. stderr is not buffered without bound.
std::optional<std::vector<unsigned char>> run(const std::vector<std::string>& args,std::size_t limit,Clock::time_point deadline){
 if(args.empty()||args.front().empty()||Clock::now()>=deadline)return {};
 for(const auto& arg:args)if(arg.find('\0')!=std::string::npos)return {};
 int pair[2];if(pipe(pair)!=0)return {};Fd input(pair[0]),output(pair[1]);
 if(!input.protect()||!output.protect())return {};
 const int flags=fcntl(input.fd,F_GETFL);if(flags<0||fcntl(input.fd,F_SETFL,flags|O_NONBLOCK)<0)return {};
 SpawnActions a;if(!a.initialized||posix_spawn_file_actions_addopen(&a.actions,STDIN_FILENO,"/dev/null",O_RDONLY,0)||posix_spawn_file_actions_addopen(&a.actions,STDERR_FILENO,"/dev/null",O_WRONLY,0)||posix_spawn_file_actions_adddup2(&a.actions,output.fd,STDOUT_FILENO)||posix_spawn_file_actions_addclose(&a.actions,input.fd)||posix_spawn_file_actions_addclose(&a.actions,output.fd))return {};
 std::vector<char*> argv;argv.reserve(args.size()+1);for(const auto& arg:args)argv.push_back(const_cast<char*>(arg.c_str()));argv.push_back(nullptr);
 Child child;pid_t pid=-1;if(posix_spawnp(&pid,argv[0],&a.actions,nullptr,argv.data(),environ)!=0)return {};child.pid=pid;output.close();
 std::vector<unsigned char> data;std::array<unsigned char,65536> block{};bool eof=false;
 while(!eof){if(Clock::now()>=deadline)return {};pollfd p{input.fd,POLLIN,0};const int polled=poll(&p,1,waitMs(deadline));if(polled<0){if(errno==EINTR)continue;return {};}if(!polled)continue;if(p.revents&POLLNVAL)return {};
  for(;;){if(Clock::now()>=deadline)return {};const auto n=::read(input.fd,block.data(),block.size());if(n==0){eof=true;break;}if(n<0){if(errno==EINTR)continue;if(errno==EAGAIN||errno==EWOULDBLOCK)break;return {};}
   const auto count=static_cast<std::size_t>(n);if(count>limit-data.size())return {};data.insert(data.end(),block.begin(),block.begin()+n);
  }
 }
 input.close();int status=0;for(;;){const int result=child.wait(status,WNOHANG);if(result<0)return {};if(result>0)break;if(Clock::now()>=deadline)return {};poll(nullptr,0,waitMs(deadline));}
 if(!WIFEXITED(status)||WEXITSTATUS(status)!=0)return {};
 return data;
}
// Restrict demuxers to ordinary audio containers; no concat, HLS or playlists.
constexpr const char* formats="flac,mp3,ogg,mov,mp4,m4a,3gp,3g2,mj2,aac,matroska,webm,wav,aiff";
struct AudioInfo {unsigned rate=0,channels=0;};
std::optional<AudioInfo> probe(const std::filesystem::path& path,const FileDecoderOptions& tools,Clock::time_point deadline){
 auto bytes=run({tools.ffprobe,"-v","error","-protocol_whitelist","file,pipe","-format_whitelist",formats,"-select_streams","a:0","-show_entries","stream=sample_rate,channels","-of","default=noprint_wrappers=1",path.string()},4096,deadline);if(!bytes)return {};
 std::string result(bytes->begin(),bytes->end());std::string_view lines(result);AudioInfo info;bool rate=false,channels=false;
 while(!lines.empty()){auto end=lines.find('\n');auto line=lines.substr(0,end);if(!line.empty()&&line.back()=='\r')line.remove_suffix(1);lines=end==std::string_view::npos?std::string_view{}:lines.substr(end+1);if(line.empty())continue;
  const auto sep=line.find('=');if(sep==std::string_view::npos)return {};const auto name=line.substr(0,sep),value=line.substr(sep+1);unsigned n=0;auto parsed=std::from_chars(value.data(),value.data()+value.size(),n);if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size())return {};
  if(name=="sample_rate"&&!rate){info.rate=n;rate=true;}else if(name=="channels"&&!channels){info.channels=n;channels=true;}else return {};
 }
 if(!rate||!channels||info.rate<8000||info.rate>768000||(info.channels!=1&&info.channels!=2))return {};
 return info;
}
}
bool captureAudioFile(MatchCaptureSession& session,CaptureRole role,const std::filesystem::path& path,unsigned channel,std::size_t fft,std::size_t hop,WindowFunction window,bool allowResampling,const FileDecoderOptions& tools){
 if(!offline_capture::validRequest(session,role,fft,hop)||channel>1)return false;
 try{
  const auto local=std::filesystem::canonical(path);if(!std::filesystem::is_regular_file(local)||std::filesystem::file_size(local)>offline_capture::maxFileBytes)return false;
  // A conventional RIFF/WAVE file always takes the strict existing parser.
  {std::ifstream input(local,std::ios::binary);if(!input)return false;std::array<unsigned char,12> magic{};if(wav_detail::read(input,magic.data(),magic.size())&&wav_detail::tag(magic.data(),"RIFF")&&wav_detail::tag(magic.data()+8,"WAVE")){input.seekg(0);return captureWav(session,role,input,channel,fft,hop,window,allowResampling);}}
  if(!tools.timeoutMs||tools.timeoutMs>120000)return false;
  const auto deadline=Clock::now()+std::chrono::milliseconds(tools.timeoutMs);auto info=probe(local,tools,deadline);if(!info||channel>=info->channels||(!allowResampling&&info->rate!=session.sampleRate()))return false;
  if(info->rate!=session.sampleRate()){const double ratio=session.sampleRate()/info->rate;if(ratio<.125||ratio>8)return false;}
  const auto pan="pan=mono|c0=c"+std::to_string(channel);
  auto raw=run({tools.ffmpeg,"-nostdin","-hide_banner","-loglevel","error","-xerror","-protocol_whitelist","file,pipe","-format_whitelist",formats,"-i",local.string(),"-map","0:a:0","-vn","-sn","-dn","-af",pan,"-ar",std::to_string(info->rate),"-f","f32le","-c:a","pcm_f32le","pipe:1"},offline_capture::maxDecodedSamples*4,deadline);
  if(!raw||raw->empty()||raw->size()%4)return false;
  std::vector<float> pcm(raw->size()/4);for(std::size_t i=0;i<pcm.size();++i){pcm[i]=wav_detail::sample(raw->data()+4*i,4,3);if(!std::isfinite(pcm[i]))return false;}
  return offline_capture::captureMono(session,role,pcm,info->rate,fft,hop,window,allowResampling);
 }catch(const std::exception&){return false;}
}
}
