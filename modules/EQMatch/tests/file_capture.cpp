#include <EQMatch/FileCapture.h>
#include <EQMatch/WavCapture.h>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;}}while(false)
using namespace synthyboy::dsp;
int main(int argc,char** argv){
 // ffmpeg, ffprobe, reference, different-rate mono FLAC, malformed file,
 // a deliberately slow probe executable, then all generated codec fixtures.
 CHECK(argc>=8);FileDecoderOptions tools;tools.ffmpeg=argv[1];tools.ffprobe=argv[2];
 MatchCaptureSession session({750,1500,3000},48000);
 CHECK(captureAudioFile(session,CaptureRole::Source,argv[3],0,256,128,WindowFunction::Rectangular,false,tools));
 for(int i=7;i<argc;++i){const auto path=std::filesystem::path(argv[i]);
  CHECK(captureAudioFile(session,CaptureRole::Reference,path,1,256,128,WindowFunction::Rectangular,false,tools));
  const auto points=session.compare();CHECK(points);const double delta=(*points)[1].referenceDb-(*points)[1].sourceDb;
  const double tolerance=path.extension()==".flac"?.002:1.;
  std::cout<<path.filename().string()<<": selected channel delta "<<delta<<" dB\n";
  CHECK(std::abs(delta-20*std::log10(2.))<tolerance);
 }
 auto previous=session.compare();CHECK(previous);
 CHECK(!captureAudioFile(session,CaptureRole::Reference,argv[4],0,256,128,WindowFunction::Rectangular,false,tools));
 CHECK(session.compare()&&(*session.compare())[1].referenceDb==(*previous)[1].referenceDb);
 CHECK(!captureAudioFile(session,CaptureRole::Reference,argv[4],1,256,128,WindowFunction::Rectangular,true,tools));
 CHECK(captureAudioFile(session,CaptureRole::Reference,argv[4],0,256,128,WindowFunction::Rectangular,true,tools));
 auto converted=session.compare();CHECK(converted&&std::abs((*converted)[1].referenceDb-(*converted)[1].sourceDb)<.15);
 previous=session.compare();CHECK(previous);
 CHECK(!captureAudioFile(session,CaptureRole::Reference,argv[5],0,256,128,WindowFunction::Rectangular,true,tools));
 CHECK(!captureAudioFile(session,CaptureRole::Reference,"/no/such/synthyboy/reference.mp3",0,256,128,WindowFunction::Rectangular,true,tools));
 CHECK(!captureAudioFile(session,CaptureRole::Reference,argv[7],2,256,128,WindowFunction::Rectangular,true,tools));
 auto missing=tools;missing.ffmpeg="/no/such/ffmpeg";CHECK(!captureAudioFile(session,CaptureRole::Reference,argv[7],0,256,128,WindowFunction::Rectangular,true,missing));
 auto slow=tools;slow.ffprobe=argv[6];slow.timeoutMs=50;
 const auto started=std::chrono::steady_clock::now();CHECK(!captureAudioFile(session,CaptureRole::Reference,argv[7],0,256,128,WindowFunction::Rectangular,true,slow));
 CHECK(std::chrono::steady_clock::now()-started<std::chrono::seconds(2));
 CHECK(session.compare()&&(*session.compare())[1].referenceDb==(*previous)[1].referenceDb);
 CHECK(session.start(CaptureRole::Reference));CHECK(!captureAudioFile(session,CaptureRole::Reference,argv[7],0,256,128,WindowFunction::Rectangular,true,tools));CHECK(!session.stop());
 return EXIT_SUCCESS;
}
