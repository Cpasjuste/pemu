//
// Created by cpasjuste on 01/06/18.
//

#ifndef PGEN_UI_EMU_H
#define PGEN_UI_EMU_H

#include <string>
#include "pgen_turbo.h"

class PGENUiEmu : public pemu::UiEmu {
public:
    explicit PGENUiEmu(pemu::UiMain *ui);

    int load(const ss_api::Game &game) override;

private:
    void stop() override;

#ifdef __VITA__
    void resume() override;
#endif

    void onUpdate() override;

    void resizeVideo(bool isGameGear = false);

    void loadBios();

    void loadBram();

    void saveBram();

    void loadSram();

    void saveSram();

    std::array<pgen::TurboButton, sizeof(pgen::turboButtons)> turbo;
};

#endif //PGEN_UI_EMU_H
