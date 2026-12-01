//
// Created by cpasjuste on 29/05/18.
//

#ifndef PGEN_CONFIG_H
#define PGEN_CONFIG_H

#include "skeleton/pemu_config.h"
#include "osd.h"
#include "pgen_turbo.h"

class PGENConfig final : public PEMUConfig {
public:
    static constexpr int TURBO_FIRST = CFG_ID_ROMS + 1;
#ifdef __VITA__
    static constexpr int SCANLINE = TURBO_FIRST + sizeof(pgen::turboButtons);
#endif

    PGENConfig(Renderer *renderer, int version);

    std::vector<int> getCoreHiddenOptionToEnable() override {
        return {UI_FILTER_SYSTEM};
    }

    std::string getCoreVersion() override {
        return VERSION;
    }

    std::vector<std::string> getCoreSupportedExt() override {
        return {
            ".zip", ".md", ".smd", ".gen", ".bin",
            ".mdx", ".sms", ".gg", ".sg", ".68k",
            ".cue", ".chd", ".iso"
        };
    }

private:
    std::string getGameConfigName(const ss_api::Game &game, const std::string &) override {
        return std::to_string(game.system.id) + "_" + game.path;
    }
};

#endif //PGEN_CONFIG_H
