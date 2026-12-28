#include <SDKAdapter/GraphInteraction.h>
#include <SDKAdapter/SelectedBand.h>
#include <SDKAdapter/GraphTouch.h>
#include <SDKAdapter/GraphHostEdit.h>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do {if(!(x)){std::cerr<<__LINE__<<": "<<#x<<"\n";return EXIT_FAILURE;}}while(false)
int main(){
 using namespace synthyboy;
 mpc::GraphViewport view(20,20000);
 auto anchor=view.frequency(.5);CHECK(anchor);
 CHECK(view.zoom(.5,2));CHECK(std::abs(*view.frequency(.5)-*anchor)<1e-8);
 CHECK(view.pan(100));CHECK(view.high()<=20000);
 CHECK(!view.zoom(.5,0));CHECK(!view.setRange(8));CHECK(view.setRange(6));
 CHECK(view.gain(.5)==0.);view.reset();
 plugin::PluginConfig s;
 s.bands[0]=dsp::BandConfig{};s.bands[1]=dsp::BandConfig{};
 s.bands[0]->frequency=441;s.bands[1]->frequency=881;
 plugin::PresetManager m(48000,s);
 mpc::GraphSelection selection;
 CHECK(selection.select(m,0));CHECK(selection.select(m,1,true));
 CHECK(selection.adjust(m,48000,1,2,true,true));
 CHECK(std::abs(m.state().bands[0]->frequency-440)<1e-8);
 CHECK(std::abs(m.state().bands[1]->frequency-880)<1e-8);
 CHECK(m.state().bands[0]->gain==2);CHECK(m.state().bands[1]->gain==2);
 CHECK(!selection.adjust(m,48000,1,100,false,true));
 CHECK(m.state().bands[0]->gain==2);
 CHECK(selection.select(m,1,true));CHECK(!selection.contains(1));
 mpc::Sketch sketch;
 CHECK(sketch.append(view,.8,.5));CHECK(sketch.append(view,.2,.5));CHECK(sketch.append(view,.5,.25));
 CHECK(!sketch.append(view,2,.5));
 auto fit=sketch.fit(48000,4);CHECK(fit);CHECK(fit->finalRms<fit->initialRms);
 CHECK(mpc::Sketch::apply(m,*fit,true));CHECK(m.undo());
 CHECK(m.state().bands[0]->gain==2);
 {// One canonical selection: graph gestures, Q-Link focus and navigation share it.
  const auto& bank=m.state().bands;mpc::SelectedBand focus;focus.bind(selection.model());
  using Slot=std::optional<std::size_t>;
  CHECK(selection.select(m,0));CHECK(focus.selected(bank)==Slot{0});
  CHECK(focus.select(bank,1));CHECK(!selection.contains(0)&&selection.contains(1));
  CHECK(selection.model().step(bank,-1)==Slot{0});CHECK(focus.selected(bank)==Slot{0});
  auto ref=selection.model().ref(0);CHECK(ref);selection.model().invalidateAll(bank);
  CHECK(!selection.model().resolve(*ref)&&!focus.selected(bank)&&!selection.contains(0));
  // Sketch replacement and graph invalidation drop selection and references.
  CHECK(selection.select(m,0));auto ref2=selection.model().ref(0);CHECK(ref2);
  CHECK(mpc::Sketch::apply(m,*fit,selection,true));
  CHECK(!selection.contains(0)&&!selection.model().resolve(*ref2));CHECK(m.undo());
  CHECK(selection.select(m,0));auto ref3=selection.model().ref(0);CHECK(ref3);
  mpc::Sketch skA;mpc::GraphTouch touch(view,selection,skA);touch.invalidate();
  CHECK(!selection.contains(0)&&!selection.model().resolve(*ref3));}
 // Live path: the touch carries the persistent band id; the worker follows the band to its current slot.
 {mpc::DisplayTelemetry d;d.eqValid=true;d.bands[3].present=true;d.bands[3].enabled=true;d.bands[3].frequency=1000;d.bands[3].markerDb=0;d.bands[3].id=42;
  const mpc::EQGraphGeometry geo(600,300,20000);mpc::LiveGraphTouch live;std::optional<mpc::GraphEdit> sent;
  auto send=[&](mpc::GraphEdit e){sent=e;return true;};
  CHECK(live.event(mpc::LiveGraphTouch::Event::Down,geo.markerX(1000),geo.markerY(0),0,geo,d,1,send));
  CHECK(sent&&sent->action==mpc::GraphAction::Select&&sent->slot==3&&sent->band==42);
  dsp::BandState bank{};bank[7]=dsp::BandConfig{};bank[7]->id=42;bank[1]=dsp::BandConfig{};bank[1]->id=9;
  auto moved=mpc::resolveGraphEdit(*sent,bank);CHECK(moved&&moved->slot==7&&moved->band==42); // the band moved from slot 3 to slot 7
  bank[7].reset();CHECK(!mpc::resolveGraphEdit(*sent,bank)); // the band is gone: the edit is dropped
  mpc::GraphEdit add;add.action=mpc::GraphAction::Add;add.slot=0;CHECK(mpc::resolveGraphEdit(add,bank)->slot==0);
  bank[3]=dsp::BandConfig{};bank[3]->id=99;CHECK(!mpc::resolveGraphEdit(*sent,bank));
  mpc::GraphEdit plain;plain.slot=3;CHECK(!mpc::resolveGraphEdit(plain,bank));}
 // The worker follows a moved id even when both bands have identical values.
 // A clone in the same slot cannot inherit the old edit. Recall can revive
 // the old id, so the queue generation is a separate required check.
 {plugin::PluginConfig config;config.bands[0]=config.bands[1]=dsp::BandConfig{};
  plugin::PresetManager owner(48000,config);mpc::GraphEditQueue queue;
  dsp::BandSelection focus;CHECK(focus.select(owner.state().bands,0));
  const auto id=owner.state().bands[0]->id;CHECK(id&&owner.saveAB(0));
  const auto bytes=plugin::encodePluginState(48000,owner.state());CHECK(bytes);
  const auto automation=mpc::bandHostIndex(0,0);
  mpc::GraphEdit drag{mpc::GraphAction::Move,0,1.5,2,queue.generation(),id};
  auto moved=owner.state();mpc::carryMovedIds(moved.bands,owner.state().bands,{mpc::GraphAction::MoveSlot,0},1);
  CHECK(owner.commit(moved));focus.reconcile(owner.state().bands);
  CHECK(focus.primary()==1&&mpc::resolveGraphEdit(drag,owner.state().bands)->slot==1);
  CHECK(mpc::bandHostIndex(0,0)==automation&&mpc::bandHostIndex(*focus.primary(),0)!=automation);
  // Undo puts the band back, redo moves it again: the selection goes along both times. A slot without the band keeps the focus.
  {const auto after=owner.state().bands;CHECK(owner.undo());const auto undone=owner.state().bands;
   CHECK(mpc::followedSlot(after,undone,1)==0);CHECK(owner.redo()&&mpc::followedSlot(undone,owner.state().bands,0)==1);
   auto gone=undone;gone[0].reset();CHECK(mpc::followedSlot(undone,gone,0)==0&&mpc::followedSlot(undone,undone,5)==5);}
  auto reused=owner.state();reused.bands[1]->id=0;CHECK(owner.commit(reused));
  focus.reconcile(owner.state().bands);CHECK(focus.empty()&&!mpc::resolveGraphEdit(drag,owner.state().bands));
  CHECK(owner.recallAB(0));queue.invalidate();CHECK(owner.state().bands[0]->id==id&&!queue.push(drag));
  drag.generation=queue.generation();CHECK(owner.decodeAndCommit(*bytes));queue.invalidate();
  CHECK(owner.state().bands[0]->id==id&&!queue.push(drag));}
 // Two strokes cannot overwrite one another while the worker is awaiting a host transaction.
 {   // The queued steps of one drag become one edit; another action, drag or band starts a new one.
  using A=mpc::GraphAction;
  mpc::GraphEditQueue q;const auto g=q.generation();mpc::GraphEdit e;
  const auto step=[&](A action,double a,double b,std::uint32_t group,std::uint32_t band=5){return q.push({action,2,a,b,g,band,group});};
  CHECK(step(A::Move,2,1,7)&&step(A::Move,1.5,-3,7)&&step(A::Move,.5,.5,7)&&step(A::Q,2,0,7)&&step(A::Q,2,0,7)&&step(A::Range,1,0,8)&&step(A::Range,1.5,0,8)&&step(A::Range,1,0,9)&&
   step(A::MoveTo,440,1,9)&&step(A::MoveTo,880,1,9)&&step(A::MoveTo,220,1,9,6)&&step(A::Pan,.1,0,0)&&step(A::Pan,.1,0,0));
  const auto next=[&](A action,double a,double b){if(!q.pop(e))return false;q.absorbInto(e);return e.action==action&&std::abs(e.a-a)<1e-12&&std::abs(e.b-b)<1e-12;};
  CHECK(next(A::Move,1.5,-1.5)&&next(A::Q,4,0)&&next(A::Range,2.5,0)&&next(A::Range,1,0)&&next(A::MoveTo,880,2)&&next(A::MoveTo,220,1)&&next(A::Pan,.1,0)&&next(A::Pan,.1,0)&&!q.pop(e));
 }
 {mpc::GraphEditQueue q;mpc::GraphStroke first{},second{},pending{};mpc::GraphEdit e;
  first[0]={.125f,.5f};second[0]={.75f,.25f};
  const auto gen=q.generation();
  CHECK(q.pushStroke(first,2,gen)&&!q.pushStroke(second,2,gen));
  CHECK(q.pop(e,&pending)&&e.action==mpc::GraphAction::SketchApply&&pending==first);
  CHECK(q.pushStroke(second,2,gen)&&pending==first);
  q.invalidate();CHECK(q.pop(e,&pending)&&e.generation!=q.generation()&&pending==second);
  CHECK(!q.pushStroke(first,2,gen)&&q.pushStroke(first,2,q.generation()));
  CHECK(q.pop(e,&pending)&&pending==first);
  for(unsigned i=0;i<127;++i)CHECK(q.push({mpc::GraphAction::Select,0,0,0,q.generation(),42}));
  CHECK(!q.pushStroke(second,2,q.generation()));CHECK(q.pop(e));
  CHECK(q.pushStroke(second,2,q.generation()));}
 // Graph add and toolbar add must agree on vacancy, including hidden slot options.
 {mpc::HostBank bank;
  for(std::size_t i=0;i<bank.bands.size();++i)mpc::hostSetFactory(bank,i,mpc::hostFactory(i));
  bank.extras[0][0]=1-bank.extras[0][0];bank.extras2[1][mpc::CutSlopeFine]=.5f;
  CHECK(mpc::hostFirstVacant(bank)==2);
  CHECK(mpc::stageGraphEdit({mpc::GraphAction::Add,0,440,3},bank.bands,bank.dynamics,&bank)==2);
  CHECK(mpc::graphIdentityChange(mpc::GraphAction::MoveSlot)&&mpc::graphIdentityChange(mpc::GraphAction::Reset));
  CHECK(!mpc::graphIdentityChange(mpc::GraphAction::Move));}
 // A finger on the rim can start a vertical drag. A direct hit on the
 // adjacent Q grip is still a Q gesture.
 {mpc::DisplayTelemetry d;d.eqValid=true;d.bands[0].present=true;d.bands[0].enabled=true;d.bands[0].frequency=1000;d.bands[0].id=42;
  const mpc::EQGraphGeometry geo(1256,328,20000);
  const auto x=geo.markerX(1000),y=geo.markerY(0);
  mpc::LiveGraphTouch touch;std::optional<mpc::GraphEdit> sent;
  const auto send=[&](mpc::GraphEdit e){sent=e;return true;};
  using Event=mpc::LiveGraphTouch::Event;
  CHECK(touch.event(Event::Down,x,y+21,0,geo,d,1,send)&&sent&&sent->action==mpc::GraphAction::Select);
  CHECK(touch.event(Event::Move,x,y-19,50,geo,d,1,send)&&sent->action==mpc::GraphAction::Move&&sent->a==1&&sent->b>0);
  touch.cancel();sent.reset();
  const auto q=geo.qX(1000);
  CHECK(touch.event(Event::Down,q,y,100,geo,d,1,send)&&!sent);
  CHECK(touch.event(Event::Move,q+12,y,150,geo,d,1,send)&&sent&&sent->action==mpc::GraphAction::Q);
  d.view.piano=true;touch.cancel();sent.reset();
  CHECK(touch.event(Event::Down,x,y,200,geo,d,1,send));
  CHECK(touch.event(Event::Move,x,y-18,250,geo,d,1,send)&&sent&&sent->action==mpc::GraphAction::Move&&sent->a==1);
  const auto group=sent->historyGroup;CHECK(group!=0);
  CHECK(touch.event(Event::Move,x+22,y-18,275,geo,d,1,send)&&sent->action==mpc::GraphAction::MoveTo&&sent->b==0&&sent->historyGroup==group);
  CHECK(touch.event(Event::Up,x+22,y-18,280,geo,d,1,send));
  // With a scale chosen the drag lands on its notes only: every step of a sweep is in A minor, chromatic steps are skipped.
  d.view.scaleMask=mpc::scaleMask(2,9);
  mpc::LiveGraphTouch scale;CHECK(scale.event(Event::Down,x,y,0,geo,d,1,send));
  int notes=0;double before=0;
  for(int dx=22;dx<=220;dx+=2){
   CHECK(scale.event(Event::Move,x+dx,y,50+dx,geo,d,1,send)&&sent->action==mpc::GraphAction::MoveTo);
   const double midi=69+12*std::log2(sent->a/440);
   CHECK(std::abs(midi-std::round(midi))<1e-6&&mpc::inScale(d.view.scaleMask,int(std::lround(midi)))&&sent->a>=before);
   notes+=sent->a>before;before=sent->a;
  }
  CHECK(notes>=7);d.view.scaleMask=0;
  mpc::LiveGraphTouch another;
  CHECK(another.event(Event::Down,x,y,300,geo,d,1,send));
  CHECK(another.event(Event::Move,x,y-18,350,geo,d,1,send)&&sent->historyGroup!=0&&sent->historyGroup!=group);}
 // Ignore the static Q handle for fixed cuts and Flat Tilt. Dynamic EQ still uses the shared Q.
 {plugin::PluginConfig c;c.bands[0]=dsp::BandConfig{};c.bands[0]->type=dsp::FilterType::LowCut;c.bands[0]->cutSlope=6.;
  mpc::DisplayTelemetry d;CHECK(d.sampleEQ(c,48000)&&!d.bands[0].hasQ(false));
  c.bands[0]->cutSlope=12.;CHECK(d.sampleEQ(c,48000)&&d.bands[0].hasQ(false));
  c.bands[0]->cutSlope=0.;CHECK(d.sampleEQ(c,48000)&&d.bands[0].hasQ(false));
  c.bands[0]->type=dsp::FilterType::FlatTilt;c.dynamics[0]=dsp::DynamicConfig{};c.dynamics[0]->enabled=true;
  CHECK(d.sampleEQ(c,48000)&&!d.bands[0].hasQ(false)&&d.bands[0].hasQ(true));
  const mpc::EQGraphGeometry geo(600,300,d);
  const auto x=geo.qX(d.bands[0].frequency),y=geo.markerY(d.bands[0].markerDb);
  using E=mpc::LiveGraphTouch::Event;
  for(const bool dynamic:{false,true}){
   mpc::LiveGraphTouch live;live.dynamicPage=dynamic;
   std::optional<mpc::GraphEdit> sent;const auto send=[&](auto e){sent=e;return true;};
   CHECK(live.event(E::Down,x,y,0,geo,d,1,send));
   CHECK(live.event(E::Move,x+20,y,50,geo,d,1,send));
   CHECK(dynamic?(sent&&sent->action==mpc::GraphAction::Q):!sent);
  }
 }
 {
  mpc::DisplayTelemetry e;plugin::PluginConfig c;
  CHECK(e.sampleEQ(c,48000));
  const mpc::EQGraphGeometry geo(600,300,e);
  mpc::LiveGraphTouch live;std::optional<mpc::GraphEdit> sent;const auto send=[&](auto ev){sent=ev;return true;};
  using E=mpc::LiveGraphTouch::Event;
  const double px=geo.plot.x+geo.plot.width/2.,py=geo.plot.y+geo.plot.height/2.;
  CHECK(live.event(E::Down,px,py,0,geo,e,1,send));
  CHECK(live.event(E::Move,px+40,py+30,50,geo,e,1,send));
  CHECK(live.event(E::Up,px+40,py+30,100,geo,e,1,send));
  CHECK(!sent);   // a drag on empty space is a missed handle, two taps add a band
  for(double at:{200.,400.}){CHECK(live.event(E::Down,px,py,at,geo,e,1,send));CHECK(live.event(E::Up,px,py,at+50,geo,e,1,send));}
  CHECK(sent&&sent->action==mpc::GraphAction::Add);
  // The handles of the selected band can be grabbed 30 px from their centre; between two of them the nearer one is taken.
  e.bands[0].present=e.bands[0].enabled=e.bands[0].dynamic=true;e.bands[0].frequency=1000;e.bands[0].id=7;e.bands[0].rangeDb=-1;e.dynamicSlot=0;
  const double bx=geo.markerX(1000),by=geo.markerY(0),qx=geo.qX(1000),ry=geo.rangeY(0,-1);
  CHECK(std::abs(qx-bx)>=44&&std::abs(ry-by)>=44);
  const auto grabbed=[&](double x,double y,double dx,double dy){
   mpc::LiveGraphTouch finger;sent.reset();
   if(!finger.event(E::Down,x,y,0,geo,e,1,send)||!finger.event(E::Move,x+dx,y+dy,50,geo,e,1,send))return mpc::GraphAction::Add;
   return sent?sent->action:mpc::GraphAction::Add;
  };
  CHECK(grabbed(qx+28,by,9,0)==mpc::GraphAction::Q&&grabbed(bx+24,by,9,0)==mpc::GraphAction::Q);
  CHECK(grabbed(bx,ry+28,0,9)==mpc::GraphAction::Range&&grabbed(bx+18,by,9,0)==mpc::GraphAction::Move&&grabbed(bx-34,by,9,0)==mpc::GraphAction::Move);
 }
 // The same vertical step moves the Bell and shelf markers equally at the applied gain scale.
 {using Type=dsp::FilterType;
  using Field=plugin::BandParameter;
  constexpr double fs=48000,scale=50,step=3;
  for(const auto type:{Type::Bell,Type::LowShelf,Type::HighShelf}){
   dsp::BandConfig original;original.type=type;original.frequency=1000;original.gain=-6;
   mpc::GraphStaticValues bank{};mpc::DynamicHostValues dynamics{};
   for(const auto& item:plugin::bandFields)bank[0][std::size_t(item.field)]=float(*mpc::BandBinding::read(original,item.field));
   CHECK(mpc::stageGraphEdit({mpc::GraphAction::Move,0,1,step},bank,dynamics,nullptr,&original,scale));
   const auto edited=mpc::BandBinding::decode(original,bank[0]);
   dsp::ParametricEQ::PreparedBand before,after;
   CHECK(edited&&dsp::ParametricEQ::prepareBand(fs,original,before,scale)&&dsp::ParametricEQ::prepareBand(fs,*edited,after,scale));
   const auto response=[&](const auto& plan){return std::abs(dsp::ParametricEQ::preparedResponse(plan,original.frequency));};
   CHECK(std::abs(20*std::log10(response(after)/response(before))-step)<1e-5);
   const auto gain=bank[0][std::size_t(Field::Gain)];
   CHECK(mpc::stageGraphEdit({mpc::GraphAction::Move,0,1,step},bank,dynamics,nullptr,&original,0));
   CHECK(bank[0][std::size_t(Field::Gain)]==gain);
  }
 }
 // A vertical change on a cut with resonance changes the actual transfer
 // response, keeping the dormant gain and snapped frequency untouched.
 {using Field=plugin::BandParameter;
  const auto check=[&](dsp::FilterType type,double slope,mpc::GraphAction action){
   dsp::BandConfig cut;cut.type=type;cut.frequency=1000;cut.q=1;cut.gain=-15;cut.cutSlope=slope;
   mpc::GraphStaticValues v{};mpc::DynamicHostValues dyn{};
   for(const auto& field:plugin::bandFields)v[0][std::size_t(field.field)]=float(*mpc::BandBinding::read(cut,field.field));
   const auto before=v[0];
   if(!mpc::stageGraphEdit({action,0,action==mpc::GraphAction::MoveTo?1000.:1.,6},v,dyn,nullptr,&cut))return false;
   const auto edited=mpc::BandBinding::decode(cut,v[0]);
   if(!edited||v[0][std::size_t(Field::Gain)]!=before[std::size_t(Field::Gain)]||std::abs(edited->frequency-cut.frequency)>.001)return false;
   if(slope==6)return v[0]==before;
   dsp::ParametricEQ::PreparedBand plan;
   return std::abs(edited->q-std::pow(10.,.3))<1e-6&&dsp::ParametricEQ::prepareBand(48000,*edited,plan)&&
     std::abs(20*std::log10(std::abs(dsp::ParametricEQ::preparedResponse(plan,1000)))-6)<1e-4;
  };
  CHECK(check(dsp::FilterType::LowCut,0,mpc::GraphAction::Move));
  CHECK(check(dsp::FilterType::HighCut,0,mpc::GraphAction::MoveTo));
  CHECK(check(dsp::FilterType::LowCut,24,mpc::GraphAction::Move));
  CHECK(check(dsp::FilterType::HighCut,6,mpc::GraphAction::Move));}
 // A drag of a bypassed band (a Move or a MoveTo) switches it on, so that its gain and curve show.
 {mpc::GraphStaticValues v{};mpc::DynamicHostValues dyn{};
  for(std::size_t i=0;i<v.size();++i)CHECK(mpc::stageGraphEdit(mpc::GraphEdit{mpc::GraphAction::Reset,i},v,dyn));
  const auto en=std::size_t(plugin::BandParameter::Enabled);
  CHECK(v[0][en]<.5f&&mpc::stageGraphEdit(mpc::GraphEdit{mpc::GraphAction::Move,0,1.5,3},v,dyn)&&v[0][en]>=.5f);
  CHECK(mpc::stageGraphEdit(mpc::GraphEdit{mpc::GraphAction::Reset,1},v,dyn)&&v[1][en]<.5f&&mpc::stageGraphEdit(mpc::GraphEdit{mpc::GraphAction::MoveTo,1,440,2},v,dyn)&&v[1][en]>=.5f);}
 // Selected bands move together: the same interval and gain step, each on its own note with piano snap, the others stay.
 {using Field=plugin::BandParameter;constexpr double fs=48000;
  dsp::BandState bands{};mpc::GraphStaticValues last{};mpc::DynamicHostValues dyn{};
  for(std::size_t s=0;s<last.size();++s){
   bands[s]=dsp::BandConfig{};bands[s]->frequency=s==0?440:s==1?880:300;
   for(const auto& item:plugin::bandFields)last[s][std::size_t(item.field)]=float(*mpc::BandBinding::read(*bands[s],item.field));
  }
  const auto plain=[&](const auto& v,std::size_t s,Field f){return *plugin::ParameterRegistry::fromNormalized(f,v[s][std::size_t(f)]);};
  const auto members=[](std::size_t s){return s<2;};
  auto moved=last;
  mpc::stageGroupMove({mpc::GraphAction::Move,0,1.5,3},members,last,bands,100,0,moved,dyn);
  CHECK(moved[0]==last[0]&&moved[2]==last[2]&&std::abs(plain(moved,1,Field::Frequency)-1320)<.1&&std::abs(plain(moved,1,Field::Gain)-3)<1e-4);
  const auto mask=mpc::scaleMask(2,9);const double b4=440*std::pow(2.,2/12.);
  moved=last;mpc::stageGroupMove({mpc::GraphAction::MoveTo,0,b4,0},members,last,bands,100,mask,moved,dyn);
  CHECK(std::abs(plain(moved,1,Field::Frequency)-2*b4)<.1&&moved[2]==last[2]);
  // D moved by a semitone would be D#, which is not in A minor: the band goes to a neighbouring note of the scale.
  auto off=last;auto offBands=bands;offBands[1]->frequency=440*std::pow(2.,5/12.);
  off[1][std::size_t(Field::Frequency)]=float(*mpc::BandBinding::read(*offBands[1],Field::Frequency));
  moved=off;mpc::stageGroupMove({mpc::GraphAction::MoveTo,0,440*std::pow(2.,1/12.),0},members,off,offBands,100,mask,moved,dyn);
  const double midi=69+12*std::log2(plain(moved,1,Field::Frequency)/440);
  CHECK(std::abs(midi-std::round(midi))<1e-2&&mpc::inScale(mask,int(std::lround(midi))));}
 // A group stops when its first band reaches a limit; the distances stay, also on the way back and with piano snap.
 {using Field=plugin::BandParameter;
  dsp::BandState bands{};mpc::GraphStaticValues at{};mpc::DynamicHostValues dyn{};
  for(std::size_t s=0;s<at.size();++s){
   bands[s]=dsp::BandConfig{};bands[s]->frequency=s==0?1000:15000;bands[s]->gain=s==0?0:27;
   for(const auto& item:plugin::bandFields)at[s][std::size_t(item.field)]=float(*mpc::BandBinding::read(*bands[s],item.field));
  }
  const auto member=[](std::size_t s){return s<2;};
  const auto plain=[&](std::size_t s,Field f){return *plugin::ParameterRegistry::fromNormalized(f,at[s][std::size_t(f)]);};
  const auto drag=[&](mpc::GraphEdit e,std::uint16_t mask){
   e=mpc::limitGroupEdit(e,member,at,dyn,bands,100,mask);
   auto next=at;(void)mpc::stageGraphEdit(e,next,dyn,nullptr,&*bands[0]);mpc::stageGroupMove(e,member,at,bands,100,mask,next,dyn);at=next;
  };
  for(int i=0;i<20;++i)drag({mpc::GraphAction::Move,0,1.2,1},0);
  CHECK(std::abs(plain(1,Field::Frequency)-30000)<1&&std::abs(plain(0,Field::Frequency)-2000)<1);
  CHECK(std::abs(plain(1,Field::Gain)-30)<1e-3&&std::abs(plain(0,Field::Gain)-3)<1e-3);
  for(int i=0;i<4;++i)drag({mpc::GraphAction::Move,0,1/1.2,-1},0);
  CHECK(std::abs(plain(1,Field::Frequency)/plain(0,Field::Frequency)-15)<.01&&std::abs(plain(1,Field::Gain)-plain(0,Field::Gain)-27)<1e-3);
  drag({mpc::GraphAction::MoveTo,0,440,0},0);
  const double ratio=plain(1,Field::Frequency)/plain(0,Field::Frequency);
  drag({mpc::GraphAction::MoveTo,0,7040,0},0);   // three octaves would put the other band above 30 kHz
  CHECK(plain(0,Field::Frequency)>1700&&plain(1,Field::Frequency)<=30000&&std::abs(plain(1,Field::Frequency)/plain(0,Field::Frequency)/ratio-1)<1e-3);
 }
 // Note scales: A natural minor = A B C D E F G; the piano snap lands on the nearest note of the scale (every semitone when Off).
 {
  const auto mask=mpc::scaleMask(2,9);
  for(int pc:{9,11,0,2,4,5,7})CHECK((mask>>pc)&1u);
  for(int pc:{10,1,3,6,8})CHECK(!((mask>>pc)&1u));
  CHECK(mpc::scaleMask(0,9)==0&&mpc::scaleMask(1,0)==(1u<<0|1u<<2|1u<<4|1u<<5|1u<<7|1u<<9|1u<<11));
  const auto asharp=440*std::pow(2.,1/12.);   // A#4 is not in A minor: B4 (a semitone up) or A4 (a semitone down), the nearer one wins
  const auto snapped=mpc::snapToScale(asharp*1.01,mask);CHECK(snapped&&std::abs(*snapped-440*std::pow(2.,2/12.))<.01);   // slightly above A#: B4
  const auto exactA=mpc::snapToScale(442,mask);CHECK(exactA&&std::abs(*exactA-440)<.01);
  const auto off=mpc::snapToScale(asharp,0);CHECK(off&&std::abs(*off-asharp)<.01);   // Off: every semitone
  CHECK(!mpc::snapToScale(-1,mask)&&!mpc::snapToScale(0,mask));
 }
 // Slot move from the live menu: the whole slot goes to the next slot (wrapping), the ids go along.
 {mpc::GraphStaticValues v{};mpc::DynamicHostValues dyn{};v[2][0]=.25f;v[3][0]=.75f;dyn[2][1]=.5f;
  const auto to=mpc::stageGraphEdit(mpc::GraphEdit{mpc::GraphAction::MoveSlot,2},v,dyn);
  CHECK(to&&*to==3&&v[3][0]==.25f&&v[2][0]==.75f&&dyn[3][1]==.5f&&dyn[2][1]==0);
  const auto wrap=mpc::stageGraphEdit(mpc::GraphEdit{mpc::GraphAction::MoveSlot,dsp::eq_parameters::capacity-1},v,dyn);CHECK(wrap&&*wrap==0);
  dsp::BandState before{};before[2]=dsp::BandConfig{};before[2]->id=11;before[3]=dsp::BandConfig{};before[3]->id=12;auto next=before;
  mpc::GraphEdit mv;mv.action=mpc::GraphAction::MoveSlot;mv.slot=2;mpc::carryMovedIds(next,before,mv,3);CHECK(next[3]->id==11&&next[2]->id==12);
  next=before;mv.action=mpc::GraphAction::Move;mpc::carryMovedIds(next,before,mv,3);CHECK(next[3]->id==12&&next[2]->id==11);} // other actions keep the ids
 {   // Undo of a new band goes back to the band it came from, Redo to the new one. The group of Multi stays together.
  dsp::BandState before,after;
  for(std::size_t s=0;s<4;++s){dsp::BandConfig b;b.id=std::uint32_t(s+1);before[s]=b;}
  after=before;after[2]->id=9;   // slot 2 took a new band, made from the one in slot 0
  mpc::NewBands added;added.added(after,2,1);
  CHECK(added.selected(after,before,2,true)==0&&added.selected(before,after,0,false)==2);
  CHECK(added.selected(after,before,3,true)==3);   // another band was selected meanwhile
  CHECK(added.selected(before,after,0,true)==0);   // Undo of a sketch brings bands back without a jump
  auto moved=before;std::swap(moved[0],moved[1]);
  CHECK(added.selected(before,moved,0,true)==1);
  dsp::BandSelection group;
  CHECK(group.select(after,1)&&group.select(after,2,true)&&group.select(after,3,true));
  const auto bits=group.bits();group.invalidateAll(before);
  mpc::reselectGroup(group,bits,after,before,3);
  CHECK(group.bits().count()==2&&group.contains(1)&&group.contains(3)&&group.primary()==3);
  mpc::reselectGroup(group,bits,after,before,0);
  CHECK(group.bits().count()==2&&!group.contains(0));   // selected, but not in the group
  mpc::reselectGroup(group,dsp::BandSelection::Bits{}.set(2),after,before,0);
  CHECK(group.bits().count()==1&&group.contains(0));
 }
 return EXIT_SUCCESS;
}
