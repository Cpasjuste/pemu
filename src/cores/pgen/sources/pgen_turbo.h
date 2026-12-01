#ifndef PGEN_TURBO_H
#define PGEN_TURBO_H

#include <array>

namespace pgen {
    constexpr char turboButtons[] = {'A', 'B', 'C', 'X', 'Y', 'Z'};
    constexpr std::array<unsigned, 5> turboRates = {0, 5, 10, 15, 20};

    class TurboButton {
    public:
        constexpr bool update(bool held, unsigned rate, unsigned framesPerSecond) {
            if (!held || rate != previousRate) {
                phase = 0;
            }
            previousRate = rate;
            if (!held || rate == 0) {
                return held;
            }

            const bool pressed = 2 * phase < framesPerSecond;
            phase = (phase + rate) % framesPerSecond;
            return pressed;
        }

    private:
        unsigned phase = 0;
        unsigned previousRate = 0;
    };
}

#endif //PGEN_TURBO_H
