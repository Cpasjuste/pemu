#include "../sources/pgen_turbo.h"

constexpr unsigned countPresses(unsigned framesPerSecond, unsigned rate) {
    pgen::TurboButton button;
    bool wasPressed = false;
    unsigned presses = 0;
    for (unsigned frame = 0; frame < framesPerSecond; ++frame) {
        const bool pressed = button.update(true, rate, framesPerSecond);
        if (pressed && !wasPressed) {
            ++presses;
        }
        wasPressed = pressed;
    }
    return presses;
}

constexpr bool checkPresets() {
    for (unsigned rate : pgen::turboRates) {
        const unsigned expected = rate == 0 ? 1 : rate;
        if (countPresses(50, rate) != expected || countPresses(60, rate) != expected) {
            return false;
        }
    }
    return true;
}

constexpr bool checkIndependentButtons() {
    pgen::TurboButton a, b;
    for (unsigned frame = 0; frame < 3; ++frame) {
        a.update(true, 10, 60);
        b.update(true, 5, 60);
    }
    return !a.update(true, 10, 60) && b.update(true, 5, 60)
        && !a.update(false, 10, 60) && a.update(true, 10, 60)
        && a.update(true, 15, 60) && a.update(true, 0, 60)
        && !a.update(false, 0, 60);
}

static_assert(checkPresets(), "Turborates must work at 50 and 60 frames per second");
static_assert(checkIndependentButtons(), "Each button must reset its cycle independently");
