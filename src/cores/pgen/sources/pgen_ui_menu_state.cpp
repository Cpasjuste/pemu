//
// Created by cpasjuste on 28/09/18.
//

#include "skeleton/pemu.h"
#include "pgen_ui_menu_state.h"
#include <cstdio>
#include <memory>

extern "C" {
#include "shared.h"
}

bool PGENUIStateMenu::loadStateCore(const char *path) {
    auto io = getUi()->getIo();
    const auto size = io->getSize(path);
    if (size < 16 || size > STATE_SIZE) return false;

    std::unique_ptr<uint8_t[]> buffer(new (std::nothrow) uint8_t[STATE_SIZE]{});
    if (!buffer) return false;

    // Genesis Plus GX's loader has no size argument. Check the size for the running ROM.
    if (size != STATE_SIZE && size != static_cast<size_t>(state_save(buffer.get()))) {
        return false;
    }
    return io->read(path, reinterpret_cast<char *>(buffer.get()), size) == size
        && state_load(buffer.get()) != 0;
}

bool PGENUIStateMenu::saveStateCore(const char *path) {
    std::unique_ptr<uint8_t[]> buffer(new (std::nothrow) uint8_t[STATE_SIZE]);
    if (!buffer) return false;
    const auto size = state_save(buffer.get());
    if (size < 16 || size > STATE_SIZE) return false;

    const std::string staged = std::string(path) + ".tmp";
    const std::string backup = std::string(path) + ".bak";
    auto file = std::fopen(staged.c_str(), "wb");
    if (!file) return false;
    const bool complete = std::fwrite(buffer.get(), 1, size, file) == static_cast<size_t>(size);
    const bool closed = std::fclose(file) == 0;
    if (complete && closed) {
        if (std::rename(staged.c_str(), path) == 0) {
            std::remove(backup.c_str());
            return true;
        }
        auto io = getUi()->getIo();
        // Some backends only rename to an unused name.
        if (io->exist(path) && !io->exist(backup) && std::rename(path, backup.c_str()) == 0) {
            if (std::rename(staged.c_str(), path) == 0) {
                std::remove(backup.c_str());
                return true;
            }
            std::rename(backup.c_str(), path);
        }
    }
    std::remove(staged.c_str());
    return false;
}
