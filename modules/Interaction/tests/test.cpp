#include <chrono>
#include <vector>
#include <algorithm>
#include <limits>
#include <string>
#include <cstdlib>
#include <iostream>
#include <cmath>
#define CHECK(x) do { if(!(x)) {std::cerr << __LINE__ << ": " << #x << "\n"; return EXIT_FAILURE;} } while(false)
#include <Interaction/Interaction.h>
using namespace synthyboy::dsp;
int main(int argc,char** argv){
BandEditor e(48000);BandConfig b;b.frequency=1000;auto a=e.add(b);CHECK(a&&*a==0);auto d=e.duplicate(*a);CHECK(d&&*d==1);CHECK(e.select(*a,true));CHECK(e.adjustSelected(2,3));CHECK(e.state()[0]->frequency==2000&&e.state()[1]->gain==3);CHECK(!e.adjustSelected(100,0));CHECK(e.state()[0]->frequency==2000);CHECK(e.eraseSelected());CHECK(!e.state()[0]&&!e.state()[1]);auto f=frequencyAt(.35,20,20000);CHECK(f);auto x=frequencyPosition(*f,20,20000);CHECK(x&&std::abs(*x-.35)<1e-12);auto p=pianoSnap(443);CHECK(p&&std::abs(*p-440)<1e-9);CHECK(!pianoSnap(0));

for(std::size_t i=0;i<ParametricEQ::capacity;++i){auto next=e.add(b);CHECK(next&&*next==i);}CHECK(!e.add(b));CHECK(!e.duplicate(0));CHECK(e.state()[0]);

// Canonical selection: focus, navigation by frequency, slot generations.
{BandEditor n(48000);BandConfig lo,mid,hi;lo.frequency=100;mid.frequency=1000;hi.frequency=8000;
 auto s2=n.add(hi),s0=n.add(lo),s1=n.add(mid);CHECK(s2&&s0&&s1&&*s2==0&&*s0==1&&*s1==2);
 CHECK(n.model().primary()==s1);CHECK(n.selection().count()==1);
 CHECK(n.step(1)==s2);CHECK(n.step(1)==s0);CHECK(n.step(-1)==s2);CHECK(n.step(-1)==s1);CHECK(n.step(-1)==s0);
 n.model().clear();CHECK(n.step(1)==s0);n.model().clear();CHECK(n.step(-1)==s2);
 auto ref=n.model().ref(*s0);CHECK(ref&&n.model().resolve(*ref)==s0);
 CHECK(n.select(*s0));CHECK(n.eraseSelected());CHECK(!n.model().resolve(*ref));CHECK(!n.model().ref(*s0));
 auto again=n.add(lo);CHECK(again&&*again==*s0);CHECK(!n.model().resolve(*ref)); // reused slot is a new generation
 auto fresh=n.model().ref(*again);CHECK(fresh&&fresh->generation!=ref->generation);
 CHECK(n.replaceAll(n.state()));CHECK(!n.model().resolve(*fresh));CHECK(n.selection().none()&&!n.model().primary());
 BandEditor empty(48000);CHECK(!empty.step(1));}

// Numeric entry: text parsing and atomic, validated field edits.
{CHECK(parseNumeric("440",NumericField::Frequency)==440.);CHECK(parseNumeric(" 1,2 kHz ",NumericField::Frequency)==1200.);
 CHECK(parseNumeric("2k",NumericField::Frequency)==2000.);CHECK(parseNumeric("-3.5 dB",NumericField::Gain)==-3.5);
 CHECK(parseNumeric("+6",NumericField::Gain)==6.);CHECK(parseNumeric("0.7",NumericField::Q)==.7);
 CHECK(!parseNumeric("",NumericField::Gain));CHECK(!parseNumeric("abc",NumericField::Gain));
 CHECK(!parseNumeric("1k",NumericField::Gain));CHECK(!parseNumeric("3 Hz",NumericField::Q));CHECK(!parseNumeric("1.2.3",NumericField::Gain));
 BandEditor n(48000);BandConfig c;c.frequency=1000;auto s=n.add(c);CHECK(s);
 CHECK(n.enter(NumericField::Frequency,"2.5k"));CHECK(n.state()[*s]->frequency==2500);
 CHECK(n.enter(NumericField::Gain,"-4,5"));CHECK(n.state()[*s]->gain==-4.5);
 CHECK(!n.enter(NumericField::Frequency,"999999"));CHECK(n.state()[*s]->frequency==2500); // rejected by filter validation
 CHECK(!n.enter(NumericField::Q,"x"));CHECK(!n.setValue(7,NumericField::Gain,1));
 n.model().clear();CHECK(!n.enter(NumericField::Gain,"1"));} // no focused band
// Persistent identity: ids are assigned on add, a moved band keeps selection and BandRef, erased ids stay dead.
{BandEditor m(48000);BandConfig c;c.frequency=500;auto a=m.add(c);c.frequency=2000;auto d=m.add(c);CHECK(a&&d&&*a==0&&*d==1);
 const auto ida=m.state()[0]->id,idd=m.state()[1]->id;CHECK(ida!=0&&idd!=0&&ida!=idd);const auto ref=m.model().bandRef(1);CHECK(ref&&ref->id==idd);
 CHECK(m.select(1)&&m.move(1,9)&&!m.state()[1]&&m.state()[9]->id==idd);CHECK(m.slotOf(*ref)==9&&m.selection().test(9)&&!m.selection().test(1)&&m.model().primary()==9);
 CHECK(m.move(0,9)&&m.state()[0]->id==idd&&m.state()[9]->id==ida&&m.slotOf(*ref)==0&&m.selection().test(0)); // swap
 CHECK(m.eraseSelected()&&!m.slotOf(*ref));auto e=m.add(c);CHECK(e&&m.state()[*e]->id!=idd&&m.state()[*e]->id!=ida&&!m.slotOf(*ref)); // not reused
 auto dup=m.duplicate(9);CHECK(dup&&m.state()[*dup]->id!=m.state()[9]->id);CHECK(!m.move(3,4)&&!m.move(9,9)&&!m.move(9,99));}
// A rejected replacement must leave both selection and the id allocator intact.
for(bool wholesale:{false,true}){
 BandEditor editor(48000);
 CHECK(editor.add(b)==0);
 auto bad=editor.state();
 bad[0]->id=std::numeric_limits<std::uint32_t>::max()-1;
 bad[0]->frequency=-1;
 CHECK(!(wholesale?editor.replaceAll(bad):editor.replace(bad)));
 CHECK(editor.model().primary()==0&&editor.state()[0]->id==1);
 CHECK(editor.add(b)==1&&editor.state()[1]->id==2);
 auto ref=editor.model().ref(1);
 CHECK(ref&&editor.move(0,1)&&!editor.model().resolve(*ref));
 CHECK(!editor.setValue(0,static_cast<NumericField>(99),1));
}
CHECK(!parseNumeric("1",static_cast<NumericField>(99)));
CHECK(!parseNumeric("0."+std::string(320,'0')+"1",NumericField::Gain));
for(auto text:{"-","1e3","--0","+,","1Hzx","1\n","1,0.2","nan","inf"})
 CHECK(!parseNumeric(text,NumericField::Frequency));
for(int i=1;i<=200;++i){
 auto v=parseNumeric(std::to_string(i)+",125 KhZ",NumericField::Frequency);
 CHECK(v&&*v==i*1000+125);
}
// Independent lexicographic sort, including ties and holes.
BandState bank{};
std::vector<std::pair<double,std::size_t>> order;
for(std::size_t i=0;i<bank.size();++i)if(i%5){
 b.frequency=100+100*((13*i)%7);b.id=unsigned(i+1);bank[i]=b;
 order.emplace_back(b.frequency,i);
}
std::sort(order.begin(),order.end());
BandSelection sel;
for(int j=0;j<2;++j)for(auto entry:order)CHECK(sel.step(bank,1)==entry.second);
sel.clear();
for(auto it=order.rbegin();it!=order.rend();++it)CHECK(sel.step(bank,-1)==it->second);
if(argc==2&&std::string(argv[1])=="--measure"){
 std::cerr<<sizeof(sel)<<'\n';
 for(int k=-32;k<256;++k){
  auto t=std::chrono::steady_clock::now();
  for(int j=0;j<64;++j)if(!sel.step(bank,1))return EXIT_FAILURE;
  auto elapsed=std::chrono::steady_clock::now()-t;
  if(k>=0)std::cout<<std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count()<<'\n';
 }
}
return EXIT_SUCCESS;
}
