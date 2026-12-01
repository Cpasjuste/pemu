//
// Created by cpasjuste on 29/05/18.
//

#include "skeleton/pemu.h"
#include "pgen_config.h"

using namespace c2d;
using namespace pemu;

PGENConfig::PGENConfig(Renderer *renderer, const int version) : PEMUConfig(renderer, "PGEN", version) {
    c2d::Io *io = renderer->getIo();

    // no need for auto-scaling mode
    getOption(EMU_SCALING_MODE)->setArray({"ASPECT", "INTEGER"}, 0);

#ifdef __VITA__
    getGroup(EMULATION)->addOption({"SCANLINE", {"OFF", "ON"}, 0, SCANLINE})
        ->setComment("APPLIES AFTER RESUMING AT 2X VERTICAL SCALE OR HIGHER");
#endif

    std::vector<std::string> turboSpeeds{"OFF"};
    for (size_t i = 1; i < pgen::turboRates.size(); ++i) {
        turboSpeeds.push_back(std::to_string(pgen::turboRates[i]) + " HZ");
    }
    int turboOption = TURBO_FIRST;
    const auto gamepad = getGroup(GAMEPAD);
    for (char button : pgen::turboButtons) {
        gamepad->addOption({std::string("TURBO_") + button, turboSpeeds, 0, turboOption++});
    }

    // "romlist.cpp" (RomList::build) will also reload config, but we need new roms paths
    PEMUConfig::load();

    // add custom rom path
    addRomPath("MEGADRIVE", io->getDataPath() + "megadrive/", {1, 0, "Megadrive"});
    addRomPath("MASTERSYSTEM", io->getDataPath() + "mastersystem/", {2, 0, "Master System"});
    addRomPath("GAMEGEAR", io->getDataPath() + "gamegear/", {21, 0, "Game Gear"});
    addRomPath("MEGACD", io->getDataPath() + "megacd/", {20, 0, "Mega-CD"});
    addRomPath("SG1000", io->getDataPath() + "sg1000/", {109, 0, "SG-1000"});
    PEMUConfig::save();

    // create roms paths if needed
    const auto paths = getRomPaths();
    for (const auto &path: paths) {
        io->create(path.path);
    }
}
