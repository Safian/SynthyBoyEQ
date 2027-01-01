#pragma once
// Optional MPC OS 3.11+ Lua host bridge client (mpc-host-bridge/SynthyBoyEQHostBridge/).
// Hardware checks on MPC OS 3.11.0.12 showed mpc.filesystem only exposes {Help:function},
// io/os are disabled, and /usr/bin/MPC exports no lua_* symbols, while _G.loadfile and
// package.loadlib work in-process. The plugin atomically writes /tmp/synthyboyeq-host-cmd.lua
// (carrying the dladdr-discovered .so path, seq, cmd, and parameters) and exports seven
// zero-arg extern "C" callbacks updating in-process atomics.
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <locale>
#include <mutex>
#include <sstream>
#include <string>

#if defined(__linux__) || defined(__APPLE__)
#include <dlfcn.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace synthyboy::mpc::hostbridge {

struct LiveState {
 std::atomic<std::int64_t> lastHeartbeatMs{0};
 std::atomic<int> modeKind{0};   // 0 = unknown, 1 = Track Edit, 2 = other
 std::atomic<int> popupKind{0};  // 0 = none, 1 = Q-Links, 2 = other
 std::atomic<bool> os311{false};
};

inline LiveState& liveState() noexcept {
 static LiveState s;
 return s;
}

inline std::int64_t steadyNowMs() noexcept {
 return std::chrono::duration_cast<std::chrono::milliseconds>(
     std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace synthyboy::mpc::hostbridge

#if defined(__GNUC__) || defined(__clang__)
#define SBEQ_BRIDGE_EXPORT __attribute__((visibility("default"), used))
#else
#define SBEQ_BRIDGE_EXPORT
#endif

extern "C" {

SBEQ_BRIDGE_EXPORT inline int sbeq_bridge_heartbeat(void*) noexcept {
 synthyboy::mpc::hostbridge::liveState().lastHeartbeatMs.store(
     synthyboy::mpc::hostbridge::steadyNowMs(), std::memory_order_release);
 return 0;
}

SBEQ_BRIDGE_EXPORT inline int sbeq_bridge_os_311(void*) noexcept {
 auto& s = synthyboy::mpc::hostbridge::liveState();
 s.os311.store(true, std::memory_order_relaxed);
 s.lastHeartbeatMs.store(synthyboy::mpc::hostbridge::steadyNowMs(), std::memory_order_release);
 return 0;
}

SBEQ_BRIDGE_EXPORT inline int sbeq_bridge_mode_track_edit(void*) noexcept {
 auto& s = synthyboy::mpc::hostbridge::liveState();
 s.modeKind.store(1, std::memory_order_relaxed);
 s.lastHeartbeatMs.store(synthyboy::mpc::hostbridge::steadyNowMs(), std::memory_order_release);
 return 0;
}

SBEQ_BRIDGE_EXPORT inline int sbeq_bridge_mode_other(void*) noexcept {
 auto& s = synthyboy::mpc::hostbridge::liveState();
 s.modeKind.store(2, std::memory_order_relaxed);
 s.lastHeartbeatMs.store(synthyboy::mpc::hostbridge::steadyNowMs(), std::memory_order_release);
 return 0;
}

SBEQ_BRIDGE_EXPORT inline int sbeq_bridge_popup_none(void*) noexcept {
 auto& s = synthyboy::mpc::hostbridge::liveState();
 s.popupKind.store(0, std::memory_order_relaxed);
 s.lastHeartbeatMs.store(synthyboy::mpc::hostbridge::steadyNowMs(), std::memory_order_release);
 return 0;
}

SBEQ_BRIDGE_EXPORT inline int sbeq_bridge_popup_qlinks(void*) noexcept {
 auto& s = synthyboy::mpc::hostbridge::liveState();
 s.popupKind.store(1, std::memory_order_relaxed);
 s.lastHeartbeatMs.store(synthyboy::mpc::hostbridge::steadyNowMs(), std::memory_order_release);
 return 0;
}

SBEQ_BRIDGE_EXPORT inline int sbeq_bridge_popup_other(void*) noexcept {
 auto& s = synthyboy::mpc::hostbridge::liveState();
 s.popupKind.store(2, std::memory_order_relaxed);
 s.lastHeartbeatMs.store(synthyboy::mpc::hostbridge::steadyNowMs(), std::memory_order_release);
 return 0;
}

} // extern "C"

namespace synthyboy::mpc {

struct HostBridgeState {
 bool live = false;
 std::string version;
 std::string mode;
 std::string popup;
};

class IHostBridge {
public:
 virtual ~IHostBridge() = default;
 virtual void pollState() = 0;
 virtual bool live() const noexcept = 0;
 virtual HostBridgeState state() const = 0;
 virtual bool closePopup(int tapX, int tapY) = 0;
 virtual bool showToast(const std::string& primary, const std::string& secondary = {}) = 0;
 virtual bool requestMode(const std::string& modeName) = 0;
 virtual bool pressFKey(int key1To6) = 0;
};

inline bool hostBridgeCovered(const HostBridgeState& st, std::string& why) {
 if (!st.live) return false;
 if (!st.mode.empty() && st.mode != "Track Edit") {
  why = "host mode: " + st.mode;
  return true;
 }
 if (!st.popup.empty() && st.popup != "No Popup" && st.popup != "Q-Links") {
  why = "host popup: " + st.popup;
  return true;
 }
 return false;
}

inline std::string hostBridgeEscapeLua(const std::string& s) {
 static constexpr char kHex[] = "0123456789abcdef";
 std::string out;
 out.reserve(s.size() + 8);
 for (unsigned char c : s) {
  switch (c) {
   case '"':  out += "\\\""; break;
   case '\\': out += "\\\\"; break;
   case '\n': out += "\\n"; break;
   case '\r': out += "\\r"; break;
   case '\t': out += "\\t"; break;
   default:
    if (c < 0x20 || c == 0x7f) {
     out += "\\x";
     out += kHex[(c >> 4) & 0x0f];
     out += kHex[c & 0x0f];
    } else {
     out += static_cast<char>(c);
    }
    break;
  }
 }
 return out;
}

namespace hostbridge_detail {

inline bool writeFileAtomic(const std::string& path, const char* data, std::size_t size) {
#if defined(__linux__) || defined(__APPLE__)
 if (path.empty()) return false;
 std::string tmpl = path + ".tmp.XXXXXX";
 const int fd = ::mkstemp(tmpl.data());
 if (fd < 0) return false;
 std::size_t written = 0;
 bool ok = true;
 while (written < size) {
  const ssize_t n = ::write(fd, data + written, size - written);
  if (n < 0) {
   if (errno == EINTR) continue;
   ok = false;
   break;
  }
  written += static_cast<std::size_t>(n);
 }
 if (ok) ok = ::fchmod(fd, 0644) == 0;
 if (::close(fd) != 0) ok = false;
 if (!ok || ::rename(tmpl.c_str(), path.c_str()) != 0) {
  ::unlink(tmpl.c_str());
  return false;
 }
 return true;
#else
 (void)path;
 (void)data;
 (void)size;
 return false;
#endif
}

} // namespace hostbridge_detail

class FileHostBridge final : public IHostBridge {
public:
 static constexpr std::int64_t kHeartbeatTtlMs = 2500;
 static constexpr auto kToastDedupWindow = std::chrono::milliseconds(1500);

 explicit FileHostBridge(std::string luaCmdPath = "/tmp/synthyboyeq-host-cmd.lua",
                         std::string soPath = {})
     : luaCmdPath_(std::move(luaCmdPath)),
       soPath_(soPath.empty() ? discoverSoPath() : std::move(soPath)) {}

 static FileHostBridge& instance() {
  static FileHostBridge* b = new FileHostBridge();
  return *b;
 }

 void pollState() override {
  ensureInitFile();
  auto& ls = hostbridge::liveState();
  const std::int64_t lastHb = ls.lastHeartbeatMs.load(std::memory_order_acquire);
  if (lastHb > 0 && (hostbridge::steadyNowMs() - lastHb) <= kHeartbeatTtlMs) {
   const int mk = ls.modeKind.load(std::memory_order_relaxed);
   const int pk = ls.popupKind.load(std::memory_order_relaxed);
   const bool is311 = ls.os311.load(std::memory_order_relaxed);
   HostBridgeState next;
   next.live = true;
   next.mode = (mk == 1) ? "Track Edit" : (mk == 2 ? "Other" : "");
   next.popup = (pk == 1) ? "Q-Links" : (pk == 2 ? "Other" : "");
   next.version = is311 ? "3.11" : "";
   std::lock_guard<std::mutex> g(mu_);
   state_ = std::move(next);
   live_.store(true, std::memory_order_release);
   return;
  }
  std::lock_guard<std::mutex> g(mu_);
  live_.store(false, std::memory_order_release);
  state_ = {};
 }

 bool live() const noexcept override { return live_.load(std::memory_order_acquire); }

 HostBridgeState state() const override {
  std::lock_guard<std::mutex> g(mu_);
  return state_;
 }

 bool closePopup(int tapX, int tapY) override {
  if (!live()) return false;
  return sendCommand("close_popup", {}, 0, tapX, tapY, {}, {});
 }

 bool showToast(const std::string& primary, const std::string& secondary = {}) override {
  if (!live()) return false;
  const auto now = std::chrono::steady_clock::now();
  {
   std::lock_guard<std::mutex> g(mu_);
   if (haveToast_ && primary == lastToastPrimary_ && secondary == lastToastSecondary_
       && (now - lastToastAt_) < kToastDedupWindow)
    return true;
   lastToastPrimary_ = primary;
   lastToastSecondary_ = secondary;
   lastToastAt_ = now;
   haveToast_ = true;
  }
  const std::string toastText = secondary.empty() ? primary : (primary + ": " + secondary);
  return sendCommand("toast", toastText, 1500, 0, 0, {}, {});
 }

 bool requestMode(const std::string& modeName) override {
  if (!live() || modeName.empty()) return false;
  return sendCommand("mode", {}, 0, 0, 0, {}, modeName);
 }

 bool pressFKey(int key1To6) override {
  if (!live() || key1To6 < 1 || key1To6 > 6) return false;
  return sendCommand("fkey", {}, 0, key1To6, 0, {}, {});
 }

private:
 static std::string discoverSoPath() {
#if defined(__linux__)
  Dl_info info{};
  if (dladdr(reinterpret_cast<const void*>(&sbeq_bridge_heartbeat), &info) != 0 && info.dli_fname)
   return std::string(info.dli_fname);
#endif
  return {};
 }

 void ensureInitFile() {
  if (luaCmdPath_.empty()) return;
  if (initWritten_.load(std::memory_order_acquire)) return;
  std::lock_guard<std::mutex> g(cmdMu_);
  if (initWritten_.load(std::memory_order_relaxed)) return;
  if (writeLuaCommandLocked(0, "init", {}, 0, 0, 0, {}, {}))
   initWritten_.store(true, std::memory_order_release);
 }

 bool writeLuaCommandLocked(std::uint64_t seq, const std::string& cmd, const std::string& text, int ttl,
                            int x, int y, const std::string& key, const std::string& val) {
  if (luaCmdPath_.empty()) return false;
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << "return {so=\"" << hostBridgeEscapeLua(soPath_) << "\""
      << ",seq=" << seq
      << ",cmd=\"" << hostBridgeEscapeLua(cmd) << "\""
      << ",text=\"" << hostBridgeEscapeLua(text) << "\""
      << ",ttl=" << ttl
      << ",x=" << x
      << ",y=" << y
      << ",key=\"" << hostBridgeEscapeLua(key) << "\""
      << ",val=\"" << hostBridgeEscapeLua(val) << "\"}\n";
  const std::string s = out.str();
  return hostbridge_detail::writeFileAtomic(luaCmdPath_, s.data(), s.size());
 }

 bool sendCommand(const std::string& cmd, const std::string& text, int ttl,
                  int x, int y, const std::string& key, const std::string& val) {
  std::lock_guard<std::mutex> g(cmdMu_);
  const std::uint64_t seq = ++seq_;
  const bool ok = writeLuaCommandLocked(seq, cmd, text, ttl, x, y, key, val);
  if (ok) initWritten_.store(true, std::memory_order_release);
  return ok;
 }

 std::string luaCmdPath_;
 std::string soPath_;
 std::atomic<bool> initWritten_{false};
 mutable std::mutex mu_;
 std::mutex cmdMu_;
 std::atomic<bool> live_{false};
 HostBridgeState state_;
 std::uint64_t seq_ = 0;
 bool haveToast_ = false;
 std::string lastToastPrimary_;
 std::string lastToastSecondary_;
 std::chrono::steady_clock::time_point lastToastAt_{};
};

} // namespace synthyboy::mpc
