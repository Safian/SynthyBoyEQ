#pragma once
#include <PresetManager/PresetManager.h>
#include <filesystem>
#include <fstream>

namespace synthyboy::plugin {
// Control thread only. The caller supplies existing, trusted storage roots.
// Factory slots are read-only. Slot zero is the default in each bank.
class PresetStore {
 using Path=std::filesystem::path;
 Path factory_,user_;
 static Path slot(const Path& root,unsigned index){
  return root/(index==0?"default.sbeq":std::to_string(index)+".sbeq");
 }
 static bool readStopped(PresetManager& manager,const Path& file){
  std::error_code ec;
  if(!std::filesystem::is_regular_file(std::filesystem::symlink_status(file,ec)))return false;
  std::ifstream in(file,std::ios::binary);
  if(!in)return false;
  std::string bytes(pluginStateByteLimit+1,'\0');
  in.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));
  if(in.bad()||!in.eof())return false;
  bytes.resize(static_cast<std::size_t>(in.gcount()));
  return manager.decodeAndCommit(bytes);
 }
public:
 PresetStore(Path factory,Path user):factory_(std::move(factory)),user_(std::move(user)){}
 bool recallFactoryStopped(PresetManager& manager,unsigned index)const{
  return readStopped(manager,slot(factory_,index));
 }
 bool recallUserStopped(PresetManager& manager,unsigned index)const{
  return readStopped(manager,slot(user_,index));
 }
 bool saveUser(const PresetManager& manager,unsigned index)const{
  namespace fs=std::filesystem;
  std::error_code ec;
  if(fs::equivalent(factory_,user_,ec)||ec)return false;
  const auto bytes=manager.encode();
  if(!bytes||bytes->size()>pluginStateByteLimit)return false;
  const auto target=slot(user_,index);
  Path temp=target;temp+=".writing";
  // Acquire a private staging directory. Never overwrite another writer's work.
  struct Stage {
   Path dir,file;
   bool owned=false;
   ~Stage(){if(owned){std::error_code e;fs::remove(file,e);fs::remove(dir,e);}}
  } stage{temp,temp/"data"};
  if(!fs::create_directory(stage.dir,ec))return false;
  stage.owned=true;
  std::ofstream out(stage.file,std::ios::binary);
  out.write(bytes->data(),static_cast<std::streamsize>(bytes->size()));
  out.close();
  if(!out)return false;
  fs::rename(stage.file,target,ec);
  return !ec;
 }
};
}
