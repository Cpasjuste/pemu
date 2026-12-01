#include "../sources/pgen_audio.h"
#include <cassert>

int main() {
    c2d::SampleBuffer queue(8);
    int16_t frame[] = {7, -7, 9, -9};
    int16_t output[6] = {};
    static_assert(pgen::audioQueueLimit(966, 2) == 1932);

    assert(queue.push(frame, 4));
    pgen::fillAudio(queue, output, 2);
    assert(output[0] == 7 && output[1] == -7 && queue.space_filled() == 2);

    pgen::fillAudio(queue, output, 6);
    assert(output[0] == 9 && output[1] == -9 && queue.space_filled() == 0);
    for (int i = 2; i < 6; ++i) assert(output[i] == 0);

    pgen::fillAudio(queue, output, 6);
    for (int16_t sample : output) assert(sample == 0);
}
