#include <SDKAdapter/GraphTouch.h>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do {if(!(x)){std::cerr<<__LINE__<<": "<<#x<<"\n";return EXIT_FAILURE;}}while(false)
struct Touch {enum Kind{Down,Move,Up};Kind kind;int x,y;};
int main(){
 using namespace synthyboy;
 using T=mpc::GraphTouch;
 plugin::PluginConfig s;s.bands[0]=dsp::BandConfig{};
 plugin::PresetManager m(48000,s);
 mpc::GraphViewport view(20,20000);mpc::GraphSelection selection;mpc::Sketch sketch;
 T touch(view,selection,sketch);mpc::GraphBounds rect{100,100,1000,300};
 const int x=100+int(*view.position(s.bands[0]->frequency)*1000);
 CHECK(touch.upstream(m,48000,rect,Touch{Touch::Down,10,10},true)==T::Result::Ignored);
 CHECK(touch.upstream(m,48000,rect,Touch{Touch::Down,x,250},true)==T::Result::Handled);
 CHECK(touch.upstream(m,48000,rect,Touch{Touch::Move,x,225},true)==T::Result::Handled);
 CHECK(touch.upstream(m,48000,rect,Touch{Touch::Up,x,225},true)==T::Result::Committed);
 CHECK(std::abs(m.state().bands[0]->gain-2)<1e-10);
 CHECK(m.undo());CHECK(m.state().bands[0]->gain==0);
 touch.setMode(T::Mode::MultiSelect);
 CHECK(touch.upstream(m,48000,rect,Touch{Touch::Down,x,250})==T::Result::Handled);
 CHECK(!selection.contains(0));
 touch.setMode(T::Mode::Sketch);
 CHECK(touch.upstream(m,48000,rect,Touch{Touch::Down,200,250})==T::Result::Handled);
 CHECK(touch.upstream(m,48000,rect,Touch{Touch::Move,500,200})==T::Result::Handled);
 CHECK(touch.upstream(m,48000,rect,Touch{Touch::Up,900,250})==T::Result::Handled);
 CHECK(sketch.fit(48000,3));
 CHECK(touch.zoom(.5,2));touch.setMode(T::Mode::Pan);
 auto lo=view.low();touch.upstream(m,48000,rect,Touch{Touch::Down,500,250});
 touch.upstream(m,48000,rect,Touch{Touch::Up,400,250});CHECK(view.low()>lo);
 touch.invalidate();CHECK(!sketch.fit(48000,3));
 return EXIT_SUCCESS;
}
