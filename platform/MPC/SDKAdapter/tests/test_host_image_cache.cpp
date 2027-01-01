// HostImageCache.h: only pictures noted by an ended run go; the files of the running host and everything that is no picture stay.
#include <SDKAdapter/HostImageCache.h>
#include <filesystem>
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL "<<__LINE__<<": "#x"\n";return 1;}}while(0)
using namespace synthyboy::mpc::imagecache;
namespace fs=std::filesystem;
int main(){
 const fs::path root=fs::temp_directory_path()/("sbeq-image-cache-"+std::to_string(::getpid())),dir=root/"filmstrips";
 const std::string list=(root/"list.txt").string();
 fs::create_directories(dir);
 const auto put=[&](const char* n){std::ofstream(dir/n)<<"x";};
 const auto has=[&](const char* n){return fs::exists(dir/n);};
 std::string running;                                   // the identity that is alive
 const auto identity=[&](long){return running;};
 put("temp_1a.img");put("notes.img");put("temp_zz.img");put("temp_1a.png");
 running="10 100";CHECK(sweep(dir.c_str(),list,running,identity)==0&&has("temp_1a.img"));      // first run: notes only
 put("temp_2b.img");                                                                           // written by run 1 afterwards
 CHECK(sweep(dir.c_str(),list,running,identity)==-1&&has("temp_1a.img")&&has("temp_2b.img"));  // the same run again
 CHECK(sweep(dir.c_str(),list,"11 200",identity)==-1&&has("temp_1a.img"));                     // run 1 still goes on
 put("temp_3c.img");running="11 200";                                                          // run 2 started and wrote one
 CHECK(sweep(dir.c_str(),list,running,identity)==1&&!has("temp_1a.img")&&has("temp_2b.img")&&has("temp_3c.img"));
 running="12 300";CHECK(sweep(dir.c_str(),list,running,identity)==2&&!has("temp_2b.img")&&!has("temp_3c.img"));
 CHECK(has("notes.img")&&has("temp_zz.img")&&has("temp_1a.png"));
 {std::ofstream(list)<<"1 1\n../outside.img\ntemp_../x.img\nnotes.img\n";}                     // a list with other names removes nothing
 CHECK(sweep(dir.c_str(),list,running,identity)==0&&has("notes.img"));
 CHECK(sweep(dir.c_str(),list,"",identity)==-1&&sweep((root/"none").c_str(),list,"13 1",identity)==-1);
 CHECK(isHost("/usr/bin/MPC")&&!isHost("/usr/bin/MPC-scan")&&!isHost("/tmp/test_MPCChoiceListHost"));
#if defined(__linux__)
 CHECK(!processIdentity(static_cast<long>(::getpid())).empty()&&processIdentity(static_cast<long>(::getpid()))==processIdentity(static_cast<long>(::getpid())));
#endif
 fs::remove_all(root);
 std::cout<<"ok\n";return 0;
}
