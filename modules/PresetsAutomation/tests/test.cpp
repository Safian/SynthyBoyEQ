#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <PresetsAutomation/PresetsAutomation.h>
using namespace synthyboy::dsp;
int main(int argc,char**){
BandState s{};BandConfig b;b.frequency=1234.56789;b.gain=-5.25;s[7]=b;auto text=encodeBandState(48000,s);CHECK(text);auto d=decodeBandState(48000,*text);CHECK(d&&(*d)[7]&&(*d)[7]->frequency==b.frequency&&(*d)[7]->gain==b.gain);CHECK(!decodeBandState(48000,*text+"junk"));CHECK(!decodeBandState(48000,"SBEQ-BANDS 4\n"));BandHistory h;CHECK(h.commit(48000,s));CHECK(h.saveAB(1));CHECK(h.undo());CHECK(!h.current()[7]);CHECK(h.redo());CHECK(h.current()[7]);CHECK(h.commit(48000,BandState{}));CHECK(!h.redo());CHECK(h.recallAB(48000,1));CHECK(h.current()[7]);

CHECK(!h.commit(44100,s));CHECK(!h.recallAB(48000,0));CHECK(!decodeBandState(48000,"SBEQ-BANDS 1\n0 0 0 1000 0 1 1 999 0\n"));
CHECK(!decodeBandState(48000,*text+text->substr(text->find('\n')+1)));BandState bad=s;bad[7]->tiltSlope=100;CHECK(!encodeBandState(48000,bad));
// New bank format preserves continuous/Brickwall values; legacy parser remains strict.
BandState fractional{};b={};b.type=FilterType::HighCut;b.cutSlope=15.25;b.brickwall=true;fractional[1]=b;auto fresh=encodeBandState(48000,fractional);CHECK(fresh);auto round=decodeBandState(48000,*fresh);CHECK(round&&(*round)[1]->cutSlope==15.25&&(*round)[1]->brickwall);
auto legacy=decodeBandState(48000,"SBEQ-BANDS 1\n0 4 0 1000 0 1 1 12 0\n");CHECK(legacy&&(*legacy)[0]->cutSlope==12&&!(*legacy)[0]->brickwall);CHECK(!decodeBandState(48000,"SBEQ-BANDS 1\n0 4 0 1000 0 1 1 15.25 0\n"));
// Persistent band identity: assigned once, never reused, kept by the v3 codec; v1/v2 text has no ids.
{BandState ids{};ids[2]=BandConfig{};ids[5]=BandConfig{};ids[5]->id=7;std::uint32_t next=1;CHECK(assignBandIds(ids,next));
CHECK(ids[5]->id==7&&ids[2]->id==8&&next==9);ids[2]=std::nullopt;CHECK(assignBandIds(ids,next)&&next==9); // a vacated id is not handed out again
ids[9]=BandConfig{};ids[9]->id=7;CHECK(!validBandState(48000,ids));CHECK(assignBandIds(ids,next)&&ids[5]->id==7&&ids[9]->id==9&&validBandState(48000,ids));
auto text3=encodeBandState(48000,ids);CHECK(text3&&text3->rfind("SBEQ-BANDS 3",0)==0);auto back=decodeBandState(48000,*text3);CHECK(back&&(*back)[5]->id==7&&(*back)[9]->id==9);
auto v2=decodeBandState(48000,"SBEQ-BANDS 2\n0 0 0 1000 0 1 1 0 0 0\n");CHECK(v2&&(*v2)[0]->id==0);}
// Independent golden text for legacy import, id assignment and canonical output.
for(int version:{1,2}){
 std::string source="SBEQ-BANDS "+std::to_string(version)+"\n";
 for(int slot:{23,0})source+=std::to_string(slot)+" 0 0 1250 -3 1 1 0 0"+(version==2?" 0\n":"\n");
 const std::string golden="SBEQ-BANDS 3\n0 0 0 1250 -3 1 1 0 0 0 1\n23 0 0 1250 -3 1 1 0 0 0 2\n";
 BandHistory recall;
 for(int k=0;k<32;++k){
  auto decoded=decodeBandState(48000,source);CHECK(decoded);
  std::uint32_t next=1;CHECK(assignBandIds(*decoded,next)&&next==3);
  CHECK(recall.commit(48000,*decoded)&&recall.saveAB(0));
  CHECK(recall.commit(48000,BandState{})&&recall.recallAB(48000,0));
  CHECK(encodeBandState(48000,recall.current())==golden);
  CHECK(recall.undo()&&!recall.current()[0]&&recall.redo());
  CHECK(encodeBandState(48000,recall.current())==golden);
 }
}
if(argc>1){
 BandState bank{};
 for(std::size_t k=0;k<bank.size();++k){bank[k]=BandConfig{};bank[k]->frequency=100.+100*k;bank[k]->id=k+1;}
 std::array<double,1001> times{};std::size_t sum=0;
 for(int j=-100;j<int(times.size());++j){
  auto start=std::chrono::steady_clock::now();
  auto bytes=encodeBandState(48000,bank);CHECK(bytes);
  auto result=decodeBandState(48000,*bytes);CHECK(result);sum+=(*result)[23]->id;
  if(j>=0)times[j]=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count();
 }
 std::sort(times.begin(),times.end());std::cout<<times[500]<<" "<<times[990]<<" "<<times.back()<<" "<<sum<<"\n";
}
return EXIT_SUCCESS;
}
