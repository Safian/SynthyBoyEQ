#pragma once
#include <EQMatch/DecodedCapture.h>
#include <filesystem>
#include <string>
namespace synthyboy::dsp {
// Optional POSIX offline backend. The application owns the trusted executable
// paths and child-process environment; never call from audio or render threads.
struct FileDecoderOptions {
 std::string ffmpeg="ffmpeg",ffprobe="ffprobe";
 unsigned timeoutMs=60000;
};
// WAV uses the built-in parser. For other local files the first audio stream's
// selected mono/stereo channel is decoded by the externally installed tools.
// Unsupported, corrupt, timed-out, oversized or nonfinite data rolls back.
bool captureAudioFile(MatchCaptureSession& session,CaptureRole role,const std::filesystem::path& path,unsigned channel,std::size_t fft=2048,std::size_t hop=1024,WindowFunction window=WindowFunction::Hann,bool allowResampling=false,const FileDecoderOptions& tools={});
}
