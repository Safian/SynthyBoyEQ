#include <SpectrumDisplay/SpectrumDisplay.h>
#include <array>
#include <cstdlib>
struct Scene {bool overflow=false;std::array<float,4> bounds{},rows{};unsigned strokes=0;const auto& clipBounds()const{return bounds;}void clip(float a,float b,float c,float d){bounds={a,b,c,d};}void clip(const std::array<float,4>& c){bounds=c;}int curve(const float* p,int n,int,int){std::copy_n(p,n,rows.data());return 0;}void stroke(float,std::uint32_t){++strokes;}void fill(float,std::uint32_t){}};
int main(){using namespace synthyboy::mpcui;Scene scene;double db[]{-60,-40,-20,0};float scratch[4];if(!emitSpectrum(scene,db,4,6000,1000,3000,{0,0,100,100},{-60,0},{0xffffffffu},4,scratch,4,4)||scene.strokes!=1)return 1;if(std::abs(scene.rows.front()-66.5f)>1e-5||scene.rows.back()!=.5f||scene.bounds!=std::array<float,4>{})return 2;if(emitSpectrum(scene,db,4,6000,1000,4000,{0,0,100,100},{-60,0},{0xffffffffu},4,scratch,4,4))return 3;return EXIT_SUCCESS;}
