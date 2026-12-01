#include "pgen_benchmark.h"

#ifdef PGEN_BENCHMARK
#include <atomic>
#include <cstdio>
#include "skeleton/pemu.h"
#include "osd.h"
extern "C" {
#include "shared.h"
}

namespace {
    constexpr unsigned warmupFrames = 540;
    constexpr unsigned measuredFrames = 1200;

    struct Frame {
        unsigned interval = 0, core = 0, audioSynth = 0, audioQueue = 0;
        unsigned render = 0, gpuWait = 0, swap = 0, presents = 0;
        unsigned chdTime = 0, chdReads = 0, audioUnderruns = 0;
        unsigned m68k = 0, s68k = 0, svp = 0, vdp = 0;
    };

    Frame frames[measuredFrames];
    Frame current;
    unsigned frameNumber = 0;
    uint64_t previousStart = 0, renderStart = 0;
    std::atomic<unsigned> underruns{0};
    SDL_AudioCallback originalCallback = nullptr;

#ifdef PGEN_CORE_PROFILE
    template <typename Arg>
    void sampleCall(void (*call)(Arg), Arg arg, unsigned &duration) {
        // Detailed timings are for attribution, measured in one frame out of 16.
        if (frameNumber > warmupFrames && frameNumber % 16 == 0) {
            const auto start = pgen::benchmark::now();
            call(arg);
            duration += pgen::benchmark::now() - start;
        } else {
            call(arg);
        }
    }
#endif

    void measuredAudioCallback(void *userdata, Uint8 *stream, int len) {
        auto *audio = static_cast<c2d::SDL2Audio *>(userdata);
        audio->lock();
        const auto queued = audio->getSampleBufferQueued();
        audio->unlock();
        if (queued < len / static_cast<int>(sizeof(int16_t))) {
            underruns.fetch_add(1, std::memory_order_relaxed);
        }
        originalCallback(userdata, stream, len);
    }

    void writeTrace(unsigned fps) {
        FILE *file = std::fopen("ux0:/data/pgen/benchmark.csv", "wb");
        if (!file) return;
        std::fputs("frame,fps,interval_us,core_us,audio_synth_us,audio_queue_us,render_us,gpu_wait_us,"
                   "swap_us,presents,chd_us,chd_reads,audio_underruns,m68k_us,s68k_us,svp_us,vdp_us\n", file);
        for (unsigned i = 0; i < measuredFrames; ++i) {
            const auto &f = frames[i];
            std::fprintf(file, "%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n", i + warmupFrames + 1,
                         fps, f.interval, f.core, f.audioSynth, f.audioQueue, f.render,
                         f.gpuWait, f.swap, f.presents, f.chdTime, f.chdReads, f.audioUnderruns,
                         f.m68k, f.s68k, f.svp, f.vdp);
        }
        std::fclose(file);
    }
}

bool pgen::benchmark::beginFrame(unsigned fps) {
    const uint64_t time = now();
    current.audioUnderruns = underruns.exchange(0, std::memory_order_relaxed);
    if (frameNumber > warmupFrames) {
        current.interval = time - previousStart;
        frames[frameNumber - warmupFrames - 1] = current;
    }
    if (frameNumber == warmupFrames + measuredFrames) {
        writeTrace(fps);
        return false;
    }
    ++frameNumber;
    previousStart = time;
    current = {};
    return true;
}

uint16_t pgen::benchmark::buttons() {
    switch (frameNumber) {
        case 120:
        case 240:
        case 360:
        case 480:
            return INPUT_START;
        default:
            return 0;
    }
}

void pgen::benchmark::setCoreTime(uint64_t us) {
    current.core = us;
}

void pgen::benchmark::setAudioTime(uint64_t synthUs, uint64_t queueUs) {
    current.audioSynth = synthUs;
    current.audioQueue = queueUs;
}

void pgen::benchmark::verifyState(pemu::UiMain *ui) {
    auto *menu = ui->getUiStateMenu();
    const char *path = "ux0:/data/pgen/benchmark-state.gs0";
    const char *shortPath = "ux0:/data/pgen/benchmark-short.gs0";
    const auto original = work_ram[0];
    const bool saved = menu->saveStateCore(path);
    work_ram[0] ^= 0xff;
    const bool loaded = saved && menu->loadStateCore(path) && work_ram[0] == original;
    work_ram[0] = original;
    const bool wroteShort = ui->getIo()->write(shortPath, STATE_VERSION, 16);
    const bool rejectedShort = wroteShort && !menu->loadStateCore(shortPath) && work_ram[0] == original;
    if (auto *file = std::fopen("ux0:/data/pgen/benchmark-state.txt", "wb")) {
        std::fprintf(file, "saved=%d\nloaded=%d\nrejected_truncated=%d\n", saved, loaded, rejectedShort);
        std::fclose(file);
    }
}

extern "C" {
    void __real_vita2d_start_drawing();
    void __real_vita2d_end_drawing();
    void __real_vita2d_wait_rendering_done();
    void __real_vita2d_swap_buffers();

#ifdef PGEN_CORE_PROFILE
    void __real_m68k_run(unsigned);
    void __real_s68k_run(unsigned);
    void __real_ssp1601_run(int);
    void __real_render_line(int);

    void __wrap_m68k_run(unsigned cycles) { sampleCall(__real_m68k_run, cycles, current.m68k); }
    void __wrap_s68k_run(unsigned cycles) { sampleCall(__real_s68k_run, cycles, current.s68k); }
    void __wrap_ssp1601_run(int cycles) { sampleCall(__real_ssp1601_run, cycles, current.svp); }
    void __wrap_render_line(int line) { sampleCall(__real_render_line, line, current.vdp); }
#endif

    void __wrap_vita2d_start_drawing() {
        renderStart = pgen::benchmark::now();
        __real_vita2d_start_drawing();
    }

    void __wrap_vita2d_end_drawing() {
        __real_vita2d_end_drawing();
        current.render += pgen::benchmark::now() - renderStart;
    }

    void __wrap_vita2d_wait_rendering_done() {
        const auto start = pgen::benchmark::now();
        __real_vita2d_wait_rendering_done();
        current.gpuWait += pgen::benchmark::now() - start;
    }

    void __wrap_vita2d_swap_buffers() {
        const auto start = pgen::benchmark::now();
        __real_vita2d_swap_buffers();
        current.swap += pgen::benchmark::now() - start;
        ++current.presents;
    }

    SDL_AudioDeviceID __real_SDL_OpenAudioDevice(const char *, int, const SDL_AudioSpec *, SDL_AudioSpec *, int);

    SDL_AudioDeviceID __wrap_SDL_OpenAudioDevice(const char *device, int capture,
                                            const SDL_AudioSpec *desired, SDL_AudioSpec *obtained, int changes) {
        SDL_AudioSpec instrumented = *desired;
        if (!capture && instrumented.callback != nullptr) {
            originalCallback = instrumented.callback;
            instrumented.callback = measuredAudioCallback;
        }
        return __real_SDL_OpenAudioDevice(device, capture, &instrumented, obtained, changes);
    }

#ifdef USE_LIBCHDR
    chd_error __real_chd_read(chd_file *, uint32_t, void *);
    chd_error __wrap_chd_read(chd_file *file, uint32_t block, void *buffer) {
        const auto start = pgen::benchmark::now();
        const auto result = __real_chd_read(file, block, buffer);
        current.chdTime += pgen::benchmark::now() - start;
        ++current.chdReads;
        return result;
    }
#endif
}
#endif
