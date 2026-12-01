//
// Created by cpasjuste on 28/09/18.
//

#include "skeleton/pemu.h"
#include "pgen_ui_menu_state.h"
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
    const auto buf = (uint8_t *) malloc(STATE_SIZE);
    bool ret = false;
    if (buf) {
        const auto len = state_save(buf);
        ret = getUi()->getIo()->write(path, (const char *) buf, len);
        free(buf);
    }

    return ret;
}
