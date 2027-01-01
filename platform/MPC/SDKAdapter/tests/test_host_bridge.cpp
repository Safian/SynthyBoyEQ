#include <SDKAdapter/HostBridge.h>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <unistd.h>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); return 1; } } while (0)

namespace {

std::string readAll(const std::string& path) {
 std::ifstream in(path, std::ios::binary);
 std::ostringstream out;
 out << in.rdbuf();
 return out.str();
}

} // namespace

int main() {
 using namespace synthyboy::mpc;

 // Lua string escaping keeps quotes, backslashes, and control characters safe.
 const std::string escaped = hostBridgeEscapeLua("a\"b\\c\nd\re\tf\x01\x7f");
 CHECK(escaped == "a\\\"b\\\\c\\nd\\re\\tf\\x01\\x7f");

 char tmpl[] = "/tmp/sbeq-hb-test-XXXXXX";
 const int fd = ::mkstemp(tmpl);
 CHECK(fd >= 0);
 ::close(fd);
 const std::string cmdPath = tmpl;
 ::unlink(cmdPath.c_str());

 FileHostBridge bridge(cmdPath, "/nvme/VST2 Plugins/synthyboyeq-arm64.so");
 bridge.pollState();
 CHECK(!bridge.live());
 const std::string initLua = readAll(cmdPath);
 CHECK(initLua.find("so=\"/nvme/VST2 Plugins/synthyboyeq-arm64.so\"") != std::string::npos);
 CHECK(initLua.find("seq=0") != std::string::npos);
 CHECK(initLua.find("cmd=\"init\"") != std::string::npos);

 // Commands are rejected while bridge is offline.
 CHECK(!bridge.closePopup(10, 20));
 CHECK(!bridge.showToast("SynthyBoyEQ", "offline"));
 CHECK(!bridge.requestMode("Main"));
 CHECK(!bridge.pressFKey(1));

 // Exported C callbacks update in-process atomics directly (MPC OS 3.11.0.12 IPC).
 CHECK(sbeq_bridge_os_311(nullptr) == 0);
 CHECK(sbeq_bridge_mode_track_edit(nullptr) == 0);
 CHECK(sbeq_bridge_popup_none(nullptr) == 0);
 bridge.pollState();
 CHECK(bridge.live());
 {
  const auto st = bridge.state();
  std::string why;
  CHECK(st.version == "3.11");
  CHECK(st.mode == "Track Edit");
  CHECK(st.popup.empty());
  CHECK(!hostBridgeCovered(st, why));
 }

 CHECK(sbeq_bridge_popup_qlinks(nullptr) == 0);
 bridge.pollState();
 {
  std::string why;
  CHECK(bridge.state().popup == "Q-Links");
  CHECK(!hostBridgeCovered(bridge.state(), why));
 }

 CHECK(sbeq_bridge_popup_other(nullptr) == 0);
 bridge.pollState();
 {
  std::string why;
  CHECK(bridge.state().popup == "Other");
  CHECK(hostBridgeCovered(bridge.state(), why));
  CHECK(why == "host popup: Other");
 }

 CHECK(sbeq_bridge_popup_none(nullptr) == 0);
 CHECK(sbeq_bridge_mode_other(nullptr) == 0);
 bridge.pollState();
 {
  std::string why;
  CHECK(bridge.state().mode == "Other");
  CHECK(hostBridgeCovered(bridge.state(), why));
  CHECK(why == "host mode: Other");
 }

 // Commands emit monotonically increasing seq values and escape payloads.
 CHECK(bridge.closePopup(640, 400));
 const std::string closeLua = readAll(cmdPath);
 CHECK(closeLua.find("seq=1") != std::string::npos);
 CHECK(closeLua.find("cmd=\"close_popup\"") != std::string::npos);
 CHECK(closeLua.find("x=640,y=400") != std::string::npos);

 CHECK(bridge.showToast("SynthyBoyEQ", "Refused \"edit\""));
 const std::string toastLua = readAll(cmdPath);
 CHECK(toastLua.find("seq=2") != std::string::npos);
 CHECK(toastLua.find("cmd=\"toast\"") != std::string::npos);
 CHECK(toastLua.find("text=\"SynthyBoyEQ: Refused \\\"edit\\\"\"") != std::string::npos);
 CHECK(toastLua.find("ttl=1500") != std::string::npos);

 // Duplicate toast within 1500 ms is suppressed without bumping seq.
 CHECK(bridge.showToast("SynthyBoyEQ", "Refused \"edit\""));
 CHECK(readAll(cmdPath) == toastLua);

 CHECK(bridge.requestMode("Main"));
 CHECK(readAll(cmdPath).find("cmd=\"mode\"") != std::string::npos);
 CHECK(readAll(cmdPath).find("val=\"Main\"") != std::string::npos);

 CHECK(!bridge.pressFKey(0));
 CHECK(!bridge.pressFKey(7));
 CHECK(bridge.pressFKey(3));
 CHECK(readAll(cmdPath).find("cmd=\"fkey\"") != std::string::npos);
 CHECK(readAll(cmdPath).find("x=3") != std::string::npos);

 // Stale heartbeat expires bridge liveness.
 hostbridge::liveState().lastHeartbeatMs.store(hostbridge::steadyNowMs() - FileHostBridge::kHeartbeatTtlMs - 100, std::memory_order_release);
 bridge.pollState();
 CHECK(!bridge.live());
 CHECK(sbeq_bridge_heartbeat(nullptr) == 0);
 bridge.pollState();
 CHECK(bridge.live());

 ::unlink(cmdPath.c_str());
 return 0;
}
