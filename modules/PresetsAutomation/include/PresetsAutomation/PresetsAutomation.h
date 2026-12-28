#pragma once
#include <ParametricEQ/ParametricEQ.h>
#include <array>
#include <cstdint>
#include <type_traits>
#include <optional>
#include <vector>
#include <sstream>
#include <iomanip>
#include <locale>
#include <limits>
#include <string>
namespace synthyboy::dsp {
using BandState=std::array<std::optional<BandConfig>,ParametricEQ::capacity>;
// Valid at every rate where its frequencies, limited to the band of that rate, can be run.
inline bool validBandState(double fs,const BandState& state)noexcept{if(!std::isfinite(fs)||fs<=20)return false;for(std::size_t i=0;i<state.size();++i)if(state[i]){auto b=*state[i];if(b.frequency>eq_parameters::frequencyMax)return false;b.frequency=usableFrequency(fs,b.frequency);ParametricEQ::PreparedBand p;if(!ParametricEQ::prepareBand(fs,b,p,eq_parameters::scaleDefault,true))return false;if(b.id!=0)for(std::size_t j=0;j<i;++j)if(state[j]&&state[j]->id==b.id)return false;}return true;}
// Persistent band identity: BandConfig::id, 0 = unassigned, unique within a state, never reused by the
// allocator (`next` only grows). A band keeps its id through edits, moves between slots, undo and recall;
// a new band (add, duplicate, split, match) starts with id 0 and receives the next id. Duplicates are repaired
// in slot order (the lowest slot keeps the id). Control thread only. Returns false when the id space is exhausted.
inline bool assignBandIds(BandState& s,std::uint32_t& next)noexcept{
 for(const auto& b:s)if(b&&b->id>=next){if(b->id==std::numeric_limits<std::uint32_t>::max())return false;next=b->id+1;}
 if(next==0)next=1;
 for(std::size_t i=0;i<s.size();++i)if(s[i]){
  bool duplicate=false;for(std::size_t j=0;j<i;++j)if(s[j]&&s[j]->id==s[i]->id)duplicate=true;
  if(s[i]->id==0||duplicate){if(next==std::numeric_limits<std::uint32_t>::max())return false;s[i]->id=next++;}
 }
 return true;
}
// Versioned static-band snapshot; not a full plugin preset. Control thread only.
inline std::optional<std::string> encodeBandState(double fs,const BandState& s){if(!validBandState(fs,s))return {};std::ostringstream o;o.imbue(std::locale::classic());o<<"SBEQ-BANDS 4\n"<<std::setprecision(std::numeric_limits<double>::max_digits10);for(std::size_t i=0;i<s.size();++i)if(s[i]){const auto& b=*s[i];o<<i<<' '<<static_cast<int>(b.type)<<' '<<static_cast<int>(b.placement)<<' '<<b.frequency<<' '<<b.gain<<' '<<b.q<<' '<<b.enabled<<' '<<b.cutSlope<<' '<<b.tiltSlope<<' '<<b.brickwall<<' '<<b.id<<'\n';}return o.str();}
inline std::optional<BandState> decodeBandState(double fs,const std::string& str){if(str.size()>32768)return {};std::istringstream in(str);in.imbue(std::locale::classic());std::string magic;int version=0;if(!(in>>magic>>version)||magic!="SBEQ-BANDS"||version!=4)return {};BandState s{};for(;;){in>>std::ws;if(in.eof())break;std::size_t i;int type,place,enabled;BandConfig b;if(!(in>>i>>type>>place>>b.frequency>>b.gain>>b.q>>enabled>>b.cutSlope>>b.tiltSlope)||i>=s.size()||s[i]||type<0||type>static_cast<int>(FilterType::FlatTilt)||place<0||place>static_cast<int>(Placement::Side)||(enabled!=0&&enabled!=1))return {};b.type=static_cast<FilterType>(type);b.placement=static_cast<Placement>(place);b.enabled=enabled!=0;
 int wall;long long id;if(!(in>>wall>>id)||(wall!=0&&wall!=1)||id<0||id>std::numeric_limits<std::uint32_t>::max())return {};b.brickwall=wall!=0;b.id=static_cast<std::uint32_t>(id);
 s[i]=b;}if(!validBandState(fs,s))return {};return s;}
// Generic control-thread snapshot history. Owner validates/constructs dependencies before commit.
// Storage is reserved at construction so transactions of nothrow-copyable value types do not allocate.
template<class State> class SnapshotHistory {
 static_assert(std::is_nothrow_copy_constructible_v<State> && std::is_nothrow_copy_assignable_v<State> && std::is_nothrow_move_assignable_v<State>);
 static constexpr std::size_t limit=64;State current_{};std::uint64_t group_=0;std::vector<State> undo_,redo_;std::array<std::optional<State>,2> ab_{};
 static void push(std::vector<State>& s,const State& v){if(s.size()==limit)s.erase(s.begin());s.push_back(v);}
public:
 explicit SnapshotHistory(const State& initial=State{}):current_(initial){undo_.reserve(limit);redo_.reserve(limit);}
 SnapshotHistory(const SnapshotHistory&)=delete;
 SnapshotHistory& operator=(const SnapshotHistory&)=delete;
 const State& current()const noexcept{return current_;}
 const State* undoCandidate()const noexcept{return undo_.empty()?nullptr:&undo_.back();}
 const State* redoCandidate()const noexcept{return redo_.empty()?nullptr:&redo_.back();}
 const State* abCandidate(unsigned i)const noexcept{return i<2&&ab_[i]?&*ab_[i]:nullptr;}
 // Adjacent accepted edits in one gesture share one undo entry. A zero
 // group denotes an independent edit and breaks coalescing.
 void commit(const State& s,std::uint64_t group=0)noexcept {
  const State copy=s;
  if(group==0||group!=group_)push(undo_,current_);
  current_=copy;group_=group;redo_.clear();
 }
 // The state moves on without a step: a change that is not an edit of the user, such as automation.
 void follow(const State& s)noexcept{const State copy=s;current_=copy;}
 // Makes a step of what followed `before`, once it turns out to have been an edit.
 void insertStep(const State& before,std::uint64_t group)noexcept{push(undo_,before);group_=group;redo_.clear();}
 bool undo()noexcept{if(undo_.empty())return false;push(redo_,current_);current_=undo_.back();undo_.pop_back();group_=0;return true;}
 bool redo()noexcept{if(redo_.empty())return false;push(undo_,current_);current_=redo_.back();redo_.pop_back();group_=0;return true;}
 bool saveAB(unsigned index)noexcept{if(index>1)return false;ab_[index]=current_;return true;}
 void dropUndo()noexcept{if(!undo_.empty())undo_.pop_back();}
 void dropRedo()noexcept{if(!redo_.empty())redo_.pop_back();}
 // The replacement of a processing object takes over the entries and the A/B store and keeps its own current state.
 void adopt(const SnapshotHistory& from){undo_=from.undo_;redo_=from.redo_;ab_=from.ab_;group_=from.group_;}
};
class BandHistory {
 SnapshotHistory<BandState> history_;double fs_=0;
public:
 const BandState& current()const noexcept{return history_.current();}
 bool commit(double fs,const BandState& s){if((fs_!=0&&fs_!=fs)||!validBandState(fs,s))return false;fs_=fs;history_.commit(s);return true;}
 bool undo()noexcept{return history_.undo();}
 bool redo()noexcept{return history_.redo();}
 bool saveAB(unsigned index)noexcept{return history_.saveAB(index);}
 bool recallAB(double fs,unsigned index){const auto* c=history_.abCandidate(index);return c&&commit(fs,*c);}
};
}
