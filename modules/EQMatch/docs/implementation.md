# EQMatch — baseline implementation

The control-thread fitter takes ascending frequency samples and source/reference levels. It evaluates Bell and shelving filters with the same [ParametricEQ](../../ParametricEQ/README.md) prepared-band API used for playback. It returns editable bands and the initial and final RMS errors. The search uses bounded gain refinement after greedy selection. The numerical objective and search limits are in [mathematics](mathematics.md).

The five-argument `matchEQ(fs, points, maxBands, amount, stopRequested)` polls a caller-supplied predicate before searching, before each candidate or band removal trial, and before returning. A true value discards the entire proposal and returns an empty optional. The predicate runs on the fitting thread. The four-argument overload disables cancellation. Scratch vectors are allocated before the search. No fitting runs on the audio thread.

[Public API](../include/EQMatch/EQMatch.h) · [Targeted test](../tests/test.cpp) · [Mathematics](mathematics.md) · [Research](research.md)

## Remaining limitations

With `MatchLimits` (sixth argument; the MPC adapter always passes them) the fitted target is soft limited and faded to 0 dB outside the frequency range, and band centres and gains stay inside the limits. Without them (sketch fitting) the difference is fitted as given.

The grid is limited to 512 points and the output to 24 bands. The search fixes frequency and Q after each greedy pick and assigns equal weight to all points, including spectral-floor bins. Dense grids can still be expensive. Timing results are [host measurements](benchmarks.md).

No optimality or hardware claim.

## Capture baseline

`MatchCapture` accepts successive coherent-amplitude arrays on one fixed, ascending positive frequency grid. Both captures must share that grid; the caller must resample analyzer data when needed. It validates complete frames, gates them by their level ([mathematics](mathematics.md)) and sums squared amplitudes per 1 dB of level (90 levels, fixed storage); `compare` optionally averages the resulting dB values inside a symmetric octave radius and emits `MatchPoint` values for the existing fitter. Capture accumulation is allocation-free after construction; comparison allocates on the control/analysis owner. The caller owns the UI capture lifecycle. Comparison runs outside the audio thread. See the file capture adapter below.

`MatchCapture::addSpectrum` accepts uniform one-sided coherent-amplitude FFT bins, one channel or left and right (mean of their powers), and takes the mean power of all bins in the band of each grid point; a band narrower than a bin is interpolated. No extra FFT or allocation after construction. The host/UI must still own source selection, capture lifetime and routing.

`MatchCaptureSession` owns two role-specific captures and their lifecycle. Start clears only the selected role; frames must arrive with strictly increasing end indices in that capture. Stop reports whether any data was captured; comparison is available only outside active capture. The caller selects and holds a single analyzer source throughout a capture and owns transport gaps, FFT configuration and UI actions. [Host workflow test](../../../integration/tests/AnalyzerMatchWorkflow.cpp) feeds actual pre-EQ and external analyzer frames without a second analysis algorithm.

## 0.1.9 offline file capture

[WavCapture](../include/EQMatch/WavCapture.h) accepts an input stream containing little-endian RIFF/WAVE PCM16 or PCM24, mono or stereo, selected channel only. Sample rate must match the session; no resampling, downmix, floating-point, compressed, extensible or RF64 support. Chunk sizes, padding, format, block alignment and byte rate are validated; unknown chunks are skipped, one format and data chunk accepted, RIFF declared payload bounded to 512 MiB. Full FFT windows only; a short file is rejected. Data is converted to normalized PCM in fixed chunks and passed to the existing [SpectrumAnalyzer](../../SpectrumAnalyzer/README.md) stream. The import stages a copy of the session and commits only after a complete valid capture, leaving existing references unchanged on failure. Offline/control only; no file browser, cancellation or arbitrary format support. Source selection and file lifetime belong to the caller.

## 0.2.0 offline import extension

The existing [WavCapture](../include/EQMatch/WavCapture.h) accepts PCM 8/16/24/32 and IEEE float 32/64 RIFF/WAVE; floating samples must be finite and representable as float. Default remains strict same-rate. An explicit `allowResampling` enables offline Hann-windowed sinc interpolation with ratio bounded to [1/8, 8] and input/output limited to 8 Mi samples for conversion. Channel selection, transaction rollback, full FFT windows and RIFF checks remain in force. No compressed formats, RF64, WAVE extensible or file browser. The resampler is a quality baseline, not a standardized or optimized converter.

## 0.2.1 current compressed reference import

[FileCapture API](../include/EQMatch/FileCapture.h) and [POSIX backend](../src/FileCapture.cpp) add `captureAudioFile` to the optional `EQMatchFileDecoder` target. Enable with `SYNTHYBOYEQ_ENABLE_FILE_DECODER` (default on for native UNIX, off for cross compilation). Install trusted FFmpeg and FFprobe executables separately; the caller can configure paths and timeout via `FileDecoderOptions`. No decoder binary is vendored. Runtime licensing and deployment remain separate decisions.

WAV uses the built-in strict parser. Other supported local files are probed and decoded through separate child processes, without shell interpretation. The backend restricts protocols/container types, canonical regular files, source size (512 MiB), decoded sample count (8 Mi), timeout, mono/stereo first audio stream and explicit selected channel. The child process is killed/reaped on timeout; this is bounded offline processing, not a decoder sandbox. The application owns trusted executable paths/environment and child reaping. Nonfinite, malformed, oversized or unavailable inputs fail transactionally without altering existing captures.

[DecodedCapture](../include/EQMatch/DecodedCapture.h) owns the shared sample conversion/resampling ingestion; both file routes use it. Explicit resampling is bounded to ratios [1/8, 8] and 8 Mi input/output samples. Full FFT windows are required. No audio/render thread use. RIFF extensions unsupported by the original WAV parser remain unsupported. Tested compressed formats: FLAC, MP3, Ogg Vorbis, Opus, M4A/AAC and ADTS AAC. Codec availability depends on the installed decoder. No target file browser, MPC deployment, decoder security certification or general audio-format coverage is claimed.

[Codec test](../tests/file_capture.cpp) · [Fixture driver](../tests/run_file_capture.cmake) · Host validation.
