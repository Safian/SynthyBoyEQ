#include <CurveRenderer/CurveRenderer.h>
#include <array>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
struct RecordingScene {
 bool overflow=false,fail=false;std::array<float,4> bounds{10,10,90,90},drawClip{};std::array<float,4> rows{};unsigned curves=0,fills=0,strokes=0;int x=0,width=0;
 const auto& clipBounds()const noexcept{return bounds;}
 void clip(float a,float b,float c,float d)noexcept{bounds={a,b,c,d};}
 void clip(const std::array<float,4>& b)noexcept{bounds=b;}
 int curve(const float* data,int n,int left,int w)noexcept{if(fail){overflow=true;return -1;}++curves;drawClip=bounds;x=left;width=w;std::copy_n(data,n,rows.data());return 0;}
 void fill(float,std::uint32_t)noexcept{++fills;}
 void stroke(float,std::uint32_t)noexcept{++strokes;}
};
int main(){using namespace synthyboy::mpcui;RecordingScene scene;const auto initial=scene.bounds;float scratch[4]{};CurveStyle style{0xffffffffu,0x11111111u,1,true,0};
 CHECK(emitCurve(scene,{0,20,100,60},{-12,12},style,4,scratch,4,4,[](auto i){return -24.+16.*i;}));CHECK(scene.curves==1&&scene.fills==1&&scene.strokes==1&&scene.bounds==initial&&scene.x==0&&scene.width==100);CHECK(scene.drawClip[0]==10&&scene.drawClip[1]==20&&scene.drawClip[2]==90&&scene.drawClip[3]==80);CHECK(scene.rows[0]==79.5f&&scene.rows[3]==20.5f);
 CHECK(!emitCurve(scene,{0,20,100,60},{-12,12},style,4,scratch,4,3,[](auto){return 0.;})&&scene.curves==1);
 CHECK(!emitCurve(scene,{0,20,100,60},{-12,12},style,4,scratch,4,4,[](auto){return std::numeric_limits<double>::quiet_NaN();})&&scene.bounds==initial);
 scene.fail=true;CHECK(!emitCurve(scene,{0,20,100,60},{-12,12},style,4,scratch,4,4,[](auto){return 0.;})&&scene.bounds==initial&&scene.overflow);return EXIT_SUCCESS;}
