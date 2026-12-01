#ifndef PGEN_BENCHMARK_H
#define PGEN_BENCHMARK_H

#ifdef PGEN_BENCHMARK
#include <cstdint>
#include <psp2/kernel/processmgr.h>

namespace pemu { class UiMain; }

namespace pgen::benchmark {
    inline uint64_t now() { return sceKernelGetProcessTimeWide(); }

    bool beginFrame(unsigned fps);
    uint16_t buttons();
    void setCoreTime(uint64_t us);
    void setAudioTime(uint64_t synthUs, uint64_t queueUs);
    void verifyState(pemu::UiMain *ui);
}
#endif

#endif //PGEN_BENCHMARK_H
