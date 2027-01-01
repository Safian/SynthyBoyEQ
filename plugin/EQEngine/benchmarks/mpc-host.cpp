// Build against the pinned SDK tools/host-sim directory. Linux MPC targets only.
#define main sdkHostSimMain
#include "host_sim.cpp"
#undef main

#include <array>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <thread>
#include <unistd.h>

namespace {
using Clock = std::chrono::steady_clock;
using Microseconds = std::chrono::duration<double, std::micro>;
constexpr std::size_t audioStackBytes = 128 * 1024;
constexpr int spectralFrameSize = 8192;
// Delay of the 4x character stage. Define as 32 to measure a build up to 37f1096.
#ifndef OVERSAMPLING_DELAY
#define OVERSAMPLING_DELAY 53
#endif

struct Workload {
    bool bands = false, limiter = false, oversampling = false, fir = false;
    bool spectral = false, edits = false, activeSpectrum = false, automateOnly = false, limiterEdits = false;
    // Behind the workload name: "@natural" or "@TAPS" chooses the phase mode, "+matrix" puts the bands on Left and Mid, so the linear stage
    // runs four filters, "+dynamics" gives every band a dynamic part with the lowest threshold: the gain goes to the full Range and stands still there.
    // "+moving" lays the threshold into the signal instead, so the gain of every band moves all the time.
    // "+slope24", "+slope48" or "+slope96" makes the bells that steep, "+unlinked" sets Stereo Link of the dynamic bands to 0 %.
    // "+firstN" uses N bands instead of 24.
    // "+recall" switches twice a second between two saved states that differ in every band and in every setting that goes live, limiter mode
    // included. "+switch" does the same with single parameter writes, as a program of the plug-in does.
    int taps = 16383, slope = 0, count = 24;
    bool natural = false, matrix = false, dynamics = false, moving = false, unlinked = false, recall = false, switches = false;
};
constexpr int linearTaps[]{1023, 4095, 8191, 16383};

struct Buffers {
    std::array<std::vector<float>, 2> in, out;
    void resize(int frames) {
        for (auto& channel : in) channel.resize(frames);
        for (auto& channel : out) channel.resize(frames);
    }
};

constexpr float movingThreshold = 100.f / 144.f; // -20 dB, for full-scale noise. The parameter runs from -120 to 24 dB.
constexpr int slopeParam = 543, linkParam = 805; // b1_cutSlopeFine (every fifth) and d1_stereoLink in params.lock.
int slopeChoice(int slope) { return (slope - 6) / 3 + 1; }

std::string value(AEffect* effect, int id) {
    char text[128]{};
    disp(effect, effGetParamDisplay, id, 0, text);
    return text;
}

void configure(AEffect* effect, const Workload& load) {
    if (load.bands) {
        for (int band = 0; band < load.count; ++band) {
            setParam(effect, 2 + 6 * band, band % 2 ? .4f : .6f);
            setParam(effect, 4 + 6 * band, 1.f);
            if (load.matrix) setParam(effect, 6 + 6 * band, band % 2 ? .25f : .75f);
            if (load.dynamics) {
                const int first = band ? 192 + 7 * (band - 1) : 145;
                setParam(effect, first, load.moving ? movingThreshold : 0.f);
                setParam(effect, first + 1, band % 2 ? .7f : .3f); // Range, away from 0.
                setParam(effect, first + 6, 1.f);
            }
            if (load.slope) setParam(effect, slopeParam + 5 * band, slopeChoice(load.slope) / 31.f);
            if (load.unlinked) setParam(effect, linkParam + band, 0.f);
        }
        setParam(effect, 181, 1.f); // Analyzer FFT size.
    }
    if (load.limiter) {
        setParam(effect, 360, 1.f);
        setParam(effect, 361, .9f);
        setParam(effect, 362, .8f);
        setParam(effect, 365, 1.f); // True Peak.
        setParam(effect, 512, .5f); // 16-bit dither.
    }
    if (load.oversampling) {
        setParam(effect, 510, 1.f); // Warm character engages oversampling.
        setParam(effect, 511, 1.f);
    }
    if (load.fir) {
        setParam(effect, 508, 1.f); // Linear Phase.
        setParam(effect, 509, float(std::find(std::begin(linearTaps), std::end(linearTaps), load.taps) - linearTaps) / 3.f);
    } else if (load.natural) {
        setParam(effect, 508, .5f);
    }
    if (load.spectral) {
        setParam(effect, 520, 1.f);
        setParam(effect, 521, 1.f); // 8192-point spectral processing.
        if (load.activeSpectrum) setParam(effect, 522, (180.f - 52.f) / 240.f);
    }
}

// The other state of "+recall" and "+switch": parameter and value, from the one configure() sets.
std::vector<std::pair<int, float>> otherState(const Workload& load) {
    std::vector<std::pair<int, float>> other;
    for (int band = 0; load.bands && band < load.count; ++band) {
        other.emplace_back(2 + 6 * band, band % 2 ? .45f : .55f);
        if (load.dynamics) other.emplace_back((band ? 192 + 7 * (band - 1) : 145) + 1, band % 2 ? .65f : .35f);
    }
    other.emplace_back(503, .4f); // Gain Scale
    if (load.limiter) {
        other.emplace_back(361, .85f);
        other.emplace_back(365, 0.f); // Sample Peak
        other.emplace_back(512, 1.f); // 24-bit dither
    }
    if (load.spectral) other.emplace_back(522, (180.f - 48.f) / 240.f);
    return other;
}

double threadUs() {
    timespec stamp{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &stamp);
    return stamp.tv_sec * 1.e6 + stamp.tv_nsec / 1000.;
}

struct Trial {
    std::vector<Plug>& plugins;
    Workload workload;
    int rate, frames, seconds;
    std::vector<Buffers> buffers;
    std::vector<double> wall, cpu;
    std::vector<std::vector<char>> chunks, otherChunks;
    std::vector<std::pair<int, float>> state, other; // for "+switch"
    int callbackOver = 0, cpuOver = 0, scheduleOver = 0, hopBlocks = 0, recalls = 0, automations = 0;
    double peak = 0., controlMax = 0., hopCpuMax = 0., otherCpuMax = 0., audioCpuUs = 0.;
    // CPU time of every measured callback by its distance from the last change of "+recall" or "+switch", printed with SBEQ_TRACE set.
    std::vector<std::pair<int, double>> trace;
    // Resident memory after a tenth of the measured callbacks. Growth from there to the end is a leak or a queue that is not drained.
    long residentEarly = 0;
    long (*residentKiB)() = nullptr;
    bool finite = true;

    void run() {
        const int instances = static_cast<int>(plugins.size());
        const int second = (rate + frames - 1) / frames;
        const int measured = second * seconds;
        // The settings of the workload replace the engine: for some time two of them run. With 8192 points that took over a second.
        const int warmup = 3 * second;
        const auto period = std::chrono::duration_cast<Clock::duration>(Microseconds(1.e6 * frames / rate));
        uint32_t random = 2026;
        g.playing = true;
        auto next = Clock::now();
        for (int block = -warmup; block < measured; ++block) {
            if (block == measured / 10) residentEarly = residentKiB();
            for (auto& buffer : buffers) {
                for (int i = 0; i < frames; ++i) {
                    random = random * 1664525u + 1013904223u;
                    buffer.in[0][i] = static_cast<float>(3 * (random / 4294967296. - .5));
                    buffer.in[1][i] = -.73f * buffer.in[0][i];
                }
            }
            if (block >= 0 && (workload.recall || workload.switches) && block % (rate / frames / 2) == 0) {
                const auto before = Clock::now();
                const bool back = recalls % 2;
                for (int i = 0; i < instances; ++i) {
                    auto* effect = plugins[i].e;
                    if (workload.recall) {
                        auto& chunk = back ? chunks[i] : otherChunks[i];
                        finite &= disp(effect, effSetChunk, 0, chunk.size(), chunk.data()) != 0;
                    } else {
                        for (const auto& [id, target] : back ? state : other) setParam(effect, id, target);
                    }
                }
                ++recalls;
                controlMax = std::max(controlMax, Microseconds(Clock::now() - before).count());
            }
            if (block >= 0 && (workload.edits || workload.automateOnly || workload.limiterEdits)) {
                const auto before = Clock::now();
                if (block % std::max(1, rate / frames / 30) == 0) {
                    if (workload.limiterEdits) {
                        for (auto& plugin : plugins) setParam(plugin.e, 361, automations % 2 ? .88f : .9f);
                    } else if (workload.automateOnly) {
                        const float first = automations % 2 ? .46f : .54f;
                        for (auto& plugin : plugins) {
                            setParam(plugin.e, 2, first);
                            setParam(plugin.e, 32, 1.f - first);
                        }
                    } else {
                        const int band = automations % 24;
                        for (auto& plugin : plugins) setParam(plugin.e, 2 + band * 6, automations % 2 ? .46f : .54f);
                    }
                    ++automations;
                }
                if (workload.edits && block % std::max(1, rate / frames / 2) == 0) {
                    for (int i = 0; i < instances; ++i) {
                        auto& chunk = chunks[i];
                        if (disp(plugins[i].e, effSetChunk, 0, chunk.size(), chunk.data())) ++recalls;
                    }
                }
                controlMax = std::max(controlMax, Microseconds(Clock::now() - before).count());
            }
            std::this_thread::sleep_until(next);
            const auto start = Clock::now();
            const auto cpuStart = threadUs();
            for (int i = 0; i < instances; ++i) {
                auto& buffer = buffers[i];
                float* input[]{buffer.in[0].data(), buffer.in[1].data()};
                float* output[]{buffer.out[0].data(), buffer.out[1].data()};
                auto* effect = plugins[i].e;
                effect->processReplacing(effect, input, output, frames);
            }
            const auto end = Clock::now();
            if (block >= 0) {
                const auto elapsed = Microseconds(end - start).count();
                wall.push_back(elapsed);
                const double onCpu = threadUs() - cpuStart;
                cpu.push_back(onCpu);
                if (workload.recall || workload.switches) trace.emplace_back(block % (rate / frames / 2), onCpu);
                cpuOver += onCpu > Microseconds(period).count();
                // This estimates the original engine's hop from its input
                // position, counted from the first sample of the run.
                const int hop = spectralFrameSize / 4;
                const int sample = (block + warmup) * frames;
                if (workload.spectral && sample / hop != (sample + frames) / hop) {
                    ++hopBlocks;
                    hopCpuMax = std::max(hopCpuMax, onCpu);
                } else {
                    otherCpuMax = std::max(otherCpuMax, onCpu);
                }
                callbackOver += end - start > period;
                scheduleOver += end > next + period;
                for (const auto& buffer : buffers) {
                    for (const auto& channel : buffer.out) {
                        for (float sample : channel) {
                            finite &= std::isfinite(sample);
                            peak = std::max(peak, std::abs(double(sample)));
                        }
                    }
                }
            }
            g.samplePos += frames;
            next += period;
            // Do not create a burst of catch-up callbacks after a missed interval.
            if (end > next) next = end;
        }
        g.playing = false;
        audioCpuUs = threadUs();
    }
};

// Priority of the audio threads of the MPC application (SCHED_RR 20). At the normal one the worker threads of two instances take the
// core away, and the wall time says nothing about the plug-in.
void* audioThread(void* data) {
    sched_param priority{};
    priority.sched_priority = 20;
    if (pthread_setschedparam(pthread_self(), SCHED_RR, &priority)) std::fprintf(stderr, "No real-time priority: wall times include other threads\n");
    static_cast<Trial*>(data)->run();
    return nullptr;
}

void printTiming(const char* label, std::vector<double>& samples) {
    std::sort(samples.begin(), samples.end());
    std::printf(" %s_p50_us=%.2f %s_p99_us=%.2f %s_max_us=%.2f", label, samples[samples.size() / 2],
                label, samples[samples.size() * 99 / 100], label, samples.back());
}
}

int main(int argc, char** argv) {
    if (argc != 7) {
        std::fprintf(stderr, "Usage: %s plugin.so rate frames workload instances seconds\n", argv[0]);
        return 2;
    }
    const int rate = std::atoi(argv[2]), frames = std::atoi(argv[3]);
    const int instances = std::atoi(argv[5]), seconds = std::atoi(argv[6]);
    // The MPC offers 32 to 512 frames and announces at least 128 (SDK docs/host-contract.md).
    const int announced = std::max(frames, 128);
    if (rate < 44100 || rate > 96000 || frames < 32 || frames > 1024 ||
        instances < 1 || instances > 2 || seconds < 1 || seconds > 30) return 2;
    const std::string full = argv[4], mode = full.substr(0, full.find_first_of("@+"));
    Workload load;
    if (mode == "limiter") load = {true, true};
    else if (mode == "oversampled") load = {true, true, true};
    else if (mode == "fir") load = {true, true, false, true};
    else if (mode == "spectral") load = {true, true, false, false, true};
    else if (mode == "combined") load = {true, true, true, true, true};
    else if (mode == "spectral-active") load = {true, true, false, false, true, false, true};
    else if (mode == "combined-active") load = {true, true, true, true, true, false, true};
    else if (mode == "limiter-automation") load = {true, true, false, false, false, false, false, true};
    else if (mode == "limiter-edit") load = {true, true, false, false, false, false, false, false, true};
    else if (mode == "oversampled-automation") load = {true, true, true, false, false, false, false, true};
    else if (mode == "fir-automation") load = {true, true, false, true, false, false, false, true};
    else if (mode == "spectral-fir-automation") load = {true, true, false, true, true, false, true, true};
    else if (mode == "spectral-oversampled-automation") load = {true, true, true, false, true, false, true, true};
    else if (mode == "spectral-automation") load = {true, true, false, false, true, false, true, true};
    else if (mode == "combined-automation") load = {true, true, true, true, true, false, true, true};
    else if (mode == "churn") load = {true, true, true, false, false, true};
    else if (mode != "baseline") return 2;
    load.matrix = full.find("+matrix") != std::string::npos;
    load.dynamics = full.find("+dynamics") != std::string::npos;
    load.moving = full.find("+moving") != std::string::npos;
    if (load.moving) load.dynamics = true;
    load.recall = full.find("+recall") != std::string::npos;
    load.switches = full.find("+switch") != std::string::npos;
    load.unlinked = full.find("+unlinked") != std::string::npos;
    if (const auto at = full.find("+slope"); at != std::string::npos) {
        load.slope = std::atoi(full.c_str() + at + 6);
        if (load.slope != 24 && load.slope != 48 && load.slope != 96) return 2;
    }
    if (load.unlinked && !load.dynamics) return 2;
    if (const auto at = full.find("+first"); at != std::string::npos) load.count = std::atoi(full.c_str() + at + 6);
    if (load.count < 1 || load.count > 24) return 2;
    if (const auto at = full.find('@'); at != std::string::npos) {
        load.natural = full.compare(at + 1, 7, "natural") == 0;
        load.fir = !load.natural;
        if (load.fir) load.taps = std::atoi(full.c_str() + at + 1);
        if (load.fir && std::find(std::begin(linearTaps), std::end(linearTaps), load.taps) == std::end(linearTaps)) return 2;
    }

    alarm(seconds + 25);
    std::vector<Plug> plugins(instances);
    Trial trial{plugins, load, rate, frames, seconds};
    trial.buffers.resize(instances);
    trial.chunks.resize(instances);
    trial.otherChunks.resize(instances);
    trial.other = otherState(load);
    trial.wall.reserve(seconds * ((rate + frames - 1) / frames));
    trial.cpu.reserve(trial.wall.capacity());
    trial.trace.reserve(trial.wall.capacity());
    Report report;
    report.print = false;
    for (int i = 0; i < instances; ++i) {
        auto& plugin = plugins[i];
        plugin.path = argv[1];
        if (!mpcLoad(plugin, report, rate, announced) || plugin.e->uniqueID != 1396852049 ||
            plugin.e->numInputs != 2 || plugin.e->numOutputs != 2) return 3;
        configure(plugin.e, load);
        mpcPrepare(plugin, rate, announced);
        trial.buffers[i].resize(frames);
    }
    const double lookaheadMs = std::atof(value(plugins[0].e, 364).c_str());
    const int expectedDelay = (load.limiter ? static_cast<int>(std::lround(lookaheadMs * rate / 1000)) + 32 : 0) +
                              (load.fir ? load.taps / 2 : load.natural ? 64 : 0) + (load.spectral ? spectralFrameSize : 0) + (load.oversampling ? OVERSAMPLING_DELAY : 0);
    for (int attempt = 0; attempt < 50; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (std::all_of(plugins.begin(), plugins.end(), [expectedDelay](const Plug& plugin) {
            auto* effect = plugin.e;
            return effect->initialDelay == expectedDelay;
        })) break;
    }
    for (int i = 0; i < instances; ++i) {
        auto* effect = plugins[i].e;
        int enabled = 0;
        for (int band = 0; band < 24; ++band) enabled += getParam(effect, 4 + 6 * band) >= .5f;
        const auto limiter = value(effect, 365);
        std::printf("APPLIED instance=%d bands=%d limiter=%s delay=%d expected_delay=%d phase=%s spectral=%s"
                    " oversampling=%s slope=%s link=%s threshold=%s\n", i, enabled, getParam(effect, 360) >= .5f ? limiter.c_str() : "Off",
                    effect->initialDelay, expectedDelay, value(effect, 508).c_str(), value(effect, 520).c_str(),
                    value(effect, 511).c_str(), value(effect, slopeParam).c_str(), value(effect, linkParam).c_str(), value(effect, 145).c_str());
        if ((load.slope && std::atoi(value(effect, slopeParam + 5 * (load.count - 1)).c_str()) != load.slope) ||
            (load.unlinked && getParam(effect, linkParam + load.count - 1) != 0.f)) return 4;
        if (enabled != (load.bands ? load.count : 0) || effect->initialDelay != expectedDelay ||
            (load.limiter && (getParam(effect, 360) < .5f || limiter != "True Peak")) ||
            (load.fir && value(effect, 508) != "Linear Phase") ||
            (load.natural && value(effect, 508) != "Natural Phase") ||
            (load.spectral && value(effect, 520) != "On") ||
            (load.activeSpectrum && std::abs(std::atof(value(effect, 522).c_str()) + 52.) > .05) ||
            (load.oversampling && value(effect, 511) != "4x")) return 4;
        const auto save = [effect](std::vector<char>& chunk) {
            void* data = nullptr;
            const auto bytes = disp(effect, effGetChunk, 0, 0, &data);
            if (!data || bytes <= 0) return false;
            const auto* start = static_cast<const char*>(data);
            chunk.assign(start, start + bytes);
            return true;
        };
        if (i == 0) for (const auto& [id, target] : trial.other) trial.state.emplace_back(id, getParam(effect, id));
        if ((load.edits || load.recall) && !save(trial.chunks[i])) return 5;
        if (load.recall) {
            for (const auto& [id, target] : trial.other) setParam(effect, id, target);
            if (!save(trial.otherChunks[i])) return 5;
            for (const auto& [id, target] : trial.state) setParam(effect, id, target);
        }
    }

    const auto residentKiB = [] {
        long total = 0, resident = 0;
        if (std::FILE* file = std::fopen("/proc/self/statm", "r")) {
            if (std::fscanf(file, "%ld %ld", &total, &resident) != 2) resident = 0;
            std::fclose(file);
        }
        return resident * (sysconf(_SC_PAGESIZE) / 1024);
    };
    trial.residentKiB = residentKiB;
    rusage before{};
    getrusage(RUSAGE_SELF, &before);
    const auto pageSize = sysconf(_SC_PAGESIZE);
    if (pageSize <= 0 || audioStackBytes % static_cast<std::size_t>(pageSize)) return 6;
    const auto guard = static_cast<std::size_t>(pageSize);
    const auto mappingBytes = audioStackBytes + 2 * guard;
    void* mapping = mmap(nullptr, mappingBytes, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mapping == MAP_FAILED) return 6;
    auto* low = static_cast<unsigned char*>(mapping) + guard;
    if (mprotect(low, audioStackBytes, PROT_READ | PROT_WRITE)) return 6;
    constexpr unsigned char sentinel = 0xa5;
    std::fill_n(low, audioStackBytes, sentinel);
    pthread_attr_t attr{};
    pthread_attr_init(&attr);
    if (pthread_attr_setstack(&attr, low, audioStackBytes)) return 6;
    pthread_t audio{};
    const auto start = Clock::now();
    const int launch = pthread_create(&audio, &attr, &audioThread, &trial);
    pthread_attr_destroy(&attr);
    if (launch || pthread_join(audio, nullptr)) return 6;
    const double duration = std::chrono::duration<double>(Clock::now() - start).count();
    // Linux ARM/AArch64 stacks grow down. Include the pthread startup and exit.
    const auto* high = low + audioStackBytes;
    const auto* watermark = std::find_if(low, low + audioStackBytes,
                                         [sentinel](unsigned char byte) { return byte != sentinel; });
    const auto stackUsed = static_cast<std::size_t>(high - watermark);
    munmap(mapping, mappingBytes);
    rusage after{};
    getrusage(RUSAGE_SELF, &after);
    std::printf("RESULT rate=%d frames=%d mode=%s instances=%d blocks=%zu budget_us=%.2f", rate, frames, full.c_str(),
                instances, trial.wall.size(), 1.e6 * frames / rate);
    printTiming("wall", trial.wall);
    printTiming("cpu", trial.cpu);
    const auto userAndKernel = [](const rusage& usage) {
        return (usage.ru_utime.tv_sec + usage.ru_stime.tv_sec) +
               (usage.ru_utime.tv_usec + usage.ru_stime.tv_usec) / 1.e6;
    };
    std::printf(" callback_over=%d cpu_over=%d schedule_over=%d fft_hop_blocks=%d hop_cpu_max_us=%.2f regular_cpu_max_us=%.2f stack_reserved_kib=%zu stack_touched_bytes=%zu guard_kib=%zu peak_rss_kib=%ld"
                " rss_early_kib=%ld rss_end_kib=%ld process_cpu_pct=%.1f audio_cpu_pct=%.1f control_max_us=%.2f automations=%d recalls=%d finite=%d peak=%.6f\n",
                trial.callbackOver, trial.cpuOver, trial.scheduleOver, trial.hopBlocks, trial.hopCpuMax, trial.otherCpuMax, audioStackBytes / 1024, stackUsed, guard / 1024,
                after.ru_maxrss, trial.residentEarly, residentKiB(), 100 * (userAndKernel(after) - userAndKernel(before)) / duration,
                trial.audioCpuUs / (duration * 1.e4), trial.controlMax, trial.automations, trial.recalls, trial.finite ? 1 : 0, trial.peak);
    if (std::getenv("SBEQ_TRACE")) for (const auto& [distance, us] : trial.trace) std::printf("TRACE %d %.0f\n", distance, us);
    for (auto& plugin : plugins) mpcClose(plugin);
    return trial.finite && trial.peak > .01 ? 0 : 7;
}
