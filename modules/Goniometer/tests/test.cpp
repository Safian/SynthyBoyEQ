#include <Goniometer/Goniometer.h>
#include <cstdlib>
#include <iostream>
#include <limits>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
int main(){
 using synthyboy::dsp::goniometerPoint;
 const auto is=[](synthyboy::dsp::GoniometerPoint p,float x,float y){return p.x==x&&p.y==y;};
 CHECK(is(goniometerPoint(1,0),-.5f,.5f)&&is(goniometerPoint(0,1),.5f,.5f));   // left to the upper left, right to the upper right
 CHECK(is(goniometerPoint(.5f,.5f),0,.5f)&&is(goniometerPoint(.5f,-.5f),-.5f,0)&&is(goniometerPoint(-1,0),.5f,-.5f));
 CHECK(is(goniometerPoint(4,-4),-4,0));   // out of range values are kept, the display clips
 CHECK(is(goniometerPoint(std::numeric_limits<float>::quiet_NaN(),1),0,0)&&is(goniometerPoint(1,std::numeric_limits<float>::infinity()),0,0));
 return EXIT_SUCCESS;
}
