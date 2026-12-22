// PrepareGuard.h: prepare with an unchanged rate and block rebuilds nothing; a rebuild waits for the block in flight and holds process() in silence.
#include <SDKAdapter/PrepareGuard.h>
#include <SDKAdapter/AnalyzerScene.h>
#include <SDKAdapter/AnalyzerMailbox.h>
#include <iostream>
#include <memory>
#include <thread>
#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL "<<__LINE__<<": "#x"\n";return 1;}}while(0)
using namespace synthyboy::mpc;
int main(){
 // The SDK clears prepared_ on every effSetSampleRate / effSetBlockSize: the same values again must not rebuild; a change or a missing engine must.
 CHECK(prepareUnchanged(true,44100.,44100.,128,128));
 CHECK(!prepareUnchanged(false,44100.,44100.,128,128));
 CHECK(!prepareUnchanged(true,48000.,44100.,128,128)&&!prepareUnchanged(true,44100.,44100.,256,128)&&!prepareUnchanged(true,44100.,44100.,0,0)&&!prepareUnchanged(true,44100.,44100.,-1,0));
 // Gate: free -> enter ok; rebuild pending -> process gets silence; rebuild waits for a block in flight.
 ProcessGate g;
 CHECK(g.enter());g.leave();
 g.hold();CHECK(!g.enter()&&!g.inProcess());g.end();CHECK(g.enter());
 CHECK(!g.begin(std::chrono::milliseconds(20)));   // a block that never leaves: the rebuild must not proceed
 g.end();g.leave();
 { RebuildScope s(g);CHECK(s.ok()&&g.rebuilding()&&!g.enter()); }
 CHECK(!g.rebuilding()&&g.enter());g.leave();
 std::atomic<bool> inside{false},done{false};
 CHECK(g.enter());inside=true;
 std::thread t([&]{RebuildScope s(g);done=s.ok();});
 std::this_thread::sleep_for(std::chrono::milliseconds(30));
 CHECK(!done);g.leave();t.join();CHECK(done&&!g.rebuilding());
 // In-place reset and slot write build no 364 KB temporary: the mailbox hands out its slot.
 auto mailbox=std::make_unique<AnalyzerMailbox>();
 auto& slot=mailbox->beginWrite();slot.sequence=7;slot.valid=true;mailbox->commit();
 auto out=std::make_unique<AnalyzerFrame>();
 CHECK(mailbox->takeLatest(*out)&&out->sequence==7);
 resetInPlace(*out);CHECK(out->sequence==0&&!out->valid&&out->bins==1025);
 return 0;
}
