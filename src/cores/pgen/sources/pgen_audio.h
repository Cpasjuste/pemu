#ifndef PGEN_AUDIO_H
#define PGEN_AUDIO_H

#include <algorithm>
#include "cross2d/skeleton/audio_buffer.h"

namespace pgen {
    inline void fillAudio(c2d::SampleBuffer &queue, int16_t *output, int samples) {
        const int ready = std::min(samples, queue.space_filled());
        if (ready > 0) queue.pull(output, ready);
        std::fill(output + ready, output + samples, 0);
    }

    constexpr int audioQueueLimit(int frames, int channels) {
        return frames * channels;
    }
}

#endif //PGEN_AUDIO_H
