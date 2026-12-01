//
// Created by cpasjuste on 01/06/18.
//

#include <memory>
#include <zlib.h>
#include "skeleton/pemu.h"
#ifdef __VITA__
#include "cross2d/skeleton/stb_image_write.h"
#endif
#include "pgen_audio.h"
#include "pgen_benchmark.h"
#include "pgen_config.h"
#include "pgen_ui_emu.h"
#include "osd.h"

extern "C" {
#include "shared.h"
}

#ifdef __VITA__
namespace {
    class PGENAudio final : public SDL2Audio {
    public:
        PGENAudio(int rate, int frames) : SDL2Audio(rate, frames, fillStream) {}

        ~PGENAudio() override {
            // Stop the SDL callback before destroying the semaphore it signals.
            pause(1);
            if (spaceAvailable) SDL_DestroySemaphore(spaceAvailable);
        }

        void play(const void *data, int frames, SyncMode mode) override {
            if (!isAvailable()) return;
            if (isPaused()) pause(0);

            const int samples = pgen::audioQueueLimit(frames, getChannels());
            // PAL needs two callbacks of headroom to absorb host display pacing jitter.
            const int limit = pgen::audioQueueLimit(2 * getSamples(), getChannels());
            while (isAvailable()) {
                lock();
                if (mode != LowLatency || getSampleBufferQueued() < limit) {
                    if (getSampleBuffer()->push((int16_t *) data, samples)) {
                        waitingForSpace = false;
                        unlock();
                        return;
                    }
                }
                waitingForSpace = spaceAvailable != nullptr;
                unlock();
                if (spaceAvailable) {
                    // Bound the wait in case audio output stops delivering callbacks.
                    if (SDL_SemWaitTimeout(spaceAvailable, 50) >= 0) continue;
                }
                c2d_renderer->delayUs(1);
            }
        }

    private:
        static void fillStream(void *data, Uint8 *stream, int len) {
            auto *audio = static_cast<PGENAudio *>(static_cast<SDL2Audio *>(data));
            audio->lock();
            pgen::fillAudio(*audio->getSampleBuffer(), reinterpret_cast<int16_t *>(stream), len / sizeof(int16_t));
            if (audio->waitingForSpace) {
                audio->waitingForSpace = false;
                SDL_SemPost(audio->spaceAvailable);
            }
            audio->unlock();
        }

        SDL_sem *const spaceAvailable = SDL_CreateSemaphore(0);
        bool waitingForSpace = false;
    };

    constexpr uint8_t scanlineAlpha(int row) {
        return row % 2 == 0 ? 0 : 80;
    }

    static_assert(scanlineAlpha(0) == 0 && scanlineAlpha(1) > 0 && scanlineAlpha(2) == 0,
                  "Scanlines need one transparent and one dark texel per video row");

    class PGENVideo final : public C2DUIVideo {
    public:
        using C2DUIVideo::C2DUIVideo;

        void setScanline(bool enabled) {
            scanlineEnabled = enabled;
            updateScanline();
        }

        void updateScaling(bool vertical, bool flip) override {
            C2DUIVideo::updateScaling(vertical, flip);
            updateScanline();
        }

        int save(const std::string &path) override {
            const auto rect = getTextureRect();
            if (!m_pixels || rect.width <= 0 || rect.height <= 0) return 0;

            std::vector<uint8_t> rgb(static_cast<size_t>(rect.width) * rect.height * 3);
            auto *out = rgb.data();
            // The Vita video texture pitch reflects its backing storage, including cropped columns.
            for (int y = 0; y < rect.height; ++y) {
                const auto *row = reinterpret_cast<const uint16_t *>(m_pixels + (rect.top + y) * m_pitch)
                    + rect.left;
                for (int x = 0; x < rect.width; ++x) {
                    const unsigned red = row[x] >> 11;
                    const unsigned green = (row[x] >> 5) & 63;
                    const unsigned blue = row[x] & 31;
                    *out++ = (red << 3) | (red >> 2);
                    *out++ = (green << 2) | (green >> 4);
                    *out++ = (blue << 3) | (blue >> 2);
                }
            }
            return stbi_write_png(path.c_str(), rect.width, rect.height, 3, rgb.data(), rect.width * 3);
        }

    private:
        void updateScanline() {
            const auto size = getSize();
            const int rows = getTextureRect().height;
            const int textureRows = getTextureSize().y;
            // Below 2x, the output cannot show both halves of each source row.
            if (!scanlineEnabled || rows <= 0 || rows > textureRows || getScale().y < 2.0f) {
                if (scanline) scanline->setVisibility(Visibility::Hidden);
                return;
            }

            if (!scanline) {
                auto mask = std::make_unique<C2DTexture>(Vector2i{1, 2 * textureRows});
                if (!mask->available) return;
                mask->setFilter(Texture::Filter::Point);
                mask->setFillColor(Color::Black);
                uint8_t *pixels;
                int pitch;
                mask->lock(&pixels, &pitch);
                for (int row = 0; row < 2 * textureRows; ++row) {
                    pixels[row * pitch + 3] = scanlineAlpha(row);
                }
                mask->unlock();
                scanline = mask.release();
                add(scanline);
            }

            scanline->setTextureRect({0, 0, 1, 2 * rows});
            scanline->setSize(size);
            scanline->setVisibility(Visibility::Visible);
        }

        C2DTexture *scanline = nullptr;
        bool scanlineEnabled = false;
    };
}
#endif

static short sound_buffer[2048];

static uint32_t brm_crc[2];
static uint8 brm_format[0x40] = {
    0x5f, 0x5f, 0x5f, 0x5f, 0x5f, 0x5f, 0x5f, 0x5f, 0x5f, 0x5f, 0x5f, 0x00, 0x00, 0x00, 0x00,
    0x40,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00,
    0x53, 0x45, 0x47, 0x41, 0x5f, 0x43, 0x44, 0x5f, 0x52, 0x4f, 0x4d, 0x00, 0x01, 0x00, 0x00,
    0x00,
    0x52, 0x41, 0x4d, 0x5f, 0x43, 0x41, 0x52, 0x54, 0x52, 0x49, 0x44, 0x47, 0x45, 0x5f, 0x5f,
    0x5f
};

PGENUiEmu::PGENUiEmu(UiMain *ui) : UiEmu(ui) {
    printf("PGENUiEmu()\n");
    set_config_defaults();
    set_paths_default((ui->getIo()->getDataPath() + "bios").c_str());
}

int PGENUiEmu::load(const ss_api::Game &game) {
    currentGame = game;
    turbo = {};
    getUi()->getUiProgressBox()->setTitle(game.name);
    getUi()->getUiProgressBox()->setMessage("Please wait...");
    getUi()->getUiProgressBox()->setProgress(0);
    getUi()->getUiProgressBox()->setVisibility(Visibility::Visible);
    getUi()->getUiProgressBox()->setLayer(1000);
    getUi()->flip();

    // check for mega-cd bios before loading a rom
    if (game.system.id == 20) {
        if (!pMain->getIo()->exist(CD_BIOS_EU)
            || !pMain->getIo()->exist(CD_BIOS_US)
            || !pMain->getIo()->exist(CD_BIOS_JP)) {
            getUi()->getUiProgressBox()->setVisibility(Visibility::Hidden);
            getUi()->getUiMessageBox()->show(
                "WARNING",
                "MISSING MEGA-CD BIOS DETECTED, EMULATION WILL LIKELY NOT WORK...",
                "OK");
        }
    }

    // load genesis bios
    loadBios();

    // video init
    memset(&bitmap, 0, sizeof(bitmap));
#ifdef __VITA__
    addVideo(new PGENVideo(getUi(), &bitmap.data, &bitmap.pitch, {512, 512}));
#else
    addVideo(&bitmap.data, &bitmap.pitch, {512, 512});
#endif

    // load rom
    std::string path = game.romsPath + game.path;
    if (!load_rom((char *) path.c_str())) {
        getUi()->getUiProgressBox()->setVisibility(Visibility::Hidden);
        getUi()->getUiMessageBox()->show(
            "ERROR", "INVALID FILE OR MISSING BIOS...", "OK");
        stop();
        return -1;
    }

    // system init
    system_init();

    // audio init
    targetFps = vdp_pal ? 50 : 60;
#ifdef __VITA__
    addAudio(new PGENAudio(48000, vdp_pal ? 966 : 801));
#else
    addAudio(48000, vdp_pal ? 966 : 801);
#endif
    audio_init(audio->getSampleRate(), targetFps);

    // game gear "special" resolution handling
    if (system_hw == SYSTEM_GG || system_hw == SYSTEM_GGMS) {
        resizeVideo(true);
    }

    // load mega-cd ram if needed
    loadBram();

    loadSram();

    getUi()->getUiProgressBox()->setProgress(1);
    getUi()->flip();
    getUi()->delay(500);
    getUi()->getUiProgressBox()->setVisibility(Visibility::Hidden);

    /* reset system hardware */
    system_reset();

    return UiEmu::load(game);
}

#ifdef __VITA__
void PGENUiEmu::resume() {
    auto option = getUi()->getConfig()->get(PGENConfig::SCANLINE, true);
    static_cast<PGENVideo *>(video)->setScanline(option->getArrayIndex() != 0);
    UiEmu::resume();
}
#endif

void PGENUiEmu::stop() {
    saveBram();
    saveSram();
    audio_shutdown();
    UiEmu::stop();
}

void PGENUiEmu::onUpdate() {
    if (!isPaused()) {
#ifdef PGEN_BENCHMARK
        if (!pgen::benchmark::beginFrame(vdp_pal ? 50 : 60)) {
            pause();
            pgen::benchmark::verifyState(getUi());
            stop();
            getUi()->done = true;
            return;
        }
#endif
        // inputs
        //
        // NOTE: Genesis-Plus-GX's input.dev[]/input.pad[] arrays are NOT indexed by
        // simple player number (0-3). They're indexed by physical device "slot", per
        // core/input_hw/input.c (input_init()):
        //   slot 0     = port A, controller 1  (player 1)
        //   slot 1-3   = port A extra devices  (4-Way Play / Team Player on port A only)
        //   slot 4     = port B, controller 1  (player 2)
        //   slot 5-6   = the two extra J-CART gamepads (player 3 & player 4), which the
        //                core auto-enables when it detects a J-CART game at ROM load
        //                (cart.special & HW_J_CART) - no extra setup needed here beyond
        //                routing input to the right slot
        //   slot 7     = port B extra device (Justifier 2P)
        //
        // The old code fed physical controller index i (0..PLAYER_MAX-1) straight into
        // input.dev[i]/input.pad[i], which only lined up for player 1 (slot 0). Slots
        // 1-3 are never populated for a plain 2-controller/J-CART setup, so every other
        // physical controller was silently ignored - hence only 1 player worked, even
        // in native 2-player Mega Drive games, let alone 4-player J-CART ones.
        static const int genesisDeviceSlot[4] = {0, 4, 5, 6};
        for (int p = 0; p < 4; p++) {
            int dev = genesisDeviceSlot[p];
            unsigned int buttons = getUi()->getInput()->getButtons(p);
            input.pad[dev] = 0;
            switch (input.dev[dev]) {
                case DEVICE_PAD6B:
                case DEVICE_PAD3B:
                case DEVICE_PAD2B:
                    if (buttons & Input::Button::Up) input.pad[dev] |= INPUT_UP;
                    if (buttons & Input::Button::Down) input.pad[dev] |= INPUT_DOWN;
                    if (buttons & Input::Button::Left) input.pad[dev] |= INPUT_LEFT;
                    if (buttons & Input::Button::Right) input.pad[dev] |= INPUT_RIGHT;
                    if (buttons & Input::Button::A) input.pad[dev] |= INPUT_A;
                    if (buttons & Input::Button::B) input.pad[dev] |= INPUT_B;
                    if (buttons & Input::Button::X) input.pad[dev] |= INPUT_C;
                    if (buttons & Input::Button::Y) input.pad[dev] |= INPUT_X;
                    if (buttons & Input::Button::LT) input.pad[dev] |= INPUT_Y;
                    if (buttons & Input::Button::RT) input.pad[dev] |= INPUT_Z;
                    if (buttons & Input::Button::Select) input.pad[dev] |= INPUT_MODE;
                    if (buttons & Input::Button::Start) input.pad[dev] |= INPUT_START;
                    break;
                default:
                    break;
            }
        }

        if (input.dev[0] == DEVICE_PAD3B || input.dev[0] == DEVICE_PAD6B) {
            static constexpr uint16_t masks[] = {INPUT_A, INPUT_B, INPUT_C, INPUT_X, INPUT_Y, INPUT_Z};
            static_assert(sizeof(masks) / sizeof(masks[0]) == sizeof(pgen::turboButtons), "Turbo button count");
            auto &pad = input.pad[0];
            const auto cfg = getUi()->getConfig();
            for (size_t i = 0; i < turbo.size(); ++i) {
                const auto index = static_cast<unsigned>(cfg->get(PGENConfig::TURBO_FIRST + static_cast<int>(i), true)
                    ->getArrayIndex());
                const auto rate = index < pgen::turboRates.size() ? pgen::turboRates[index] : 0;
                if (!turbo[i].update((pad & masks[i]) != 0, rate, vdp_pal ? 50 : 60)) {
                    pad &= ~masks[i];
                }
            }
        }

        if (system_hw != SYSTEM_GG && system_hw != SYSTEM_GGMS) {
            if (bitmap.viewport.changed & 4) {
                printf("interlaced mode change: {%i, %i, %i, %i}\n",
                       bitmap.viewport.x, bitmap.viewport.y, bitmap.viewport.w, bitmap.viewport.h);
                resizeVideo();
                bitmap.viewport.changed &= ~4;
            } else if (bitmap.viewport.changed & 1) {
                printf("video mode change: {%i, %i, %i, %i}\n",
                       bitmap.viewport.x, bitmap.viewport.y, bitmap.viewport.w, bitmap.viewport.h);
                resizeVideo();
                bitmap.viewport.changed &= ~1;
            } else if (video->getTextureRect().width != bitmap.viewport.w ||
                       video->getTextureRect().height != bitmap.viewport.h) {
                printf("video rect {%i, %i} != viewport size: {%i, %i}\n",
                       video->getTextureRect().width, video->getTextureRect().height,
                       bitmap.viewport.w,
                       bitmap.viewport.h);
                resizeVideo();
            }
        }

        // genesis frame step
#ifdef PGEN_BENCHMARK
        input.pad[0] = pgen::benchmark::buttons(input.pad[0]);
        const auto coreStart = pgen::benchmark::now();
#endif
        if (system_hw == SYSTEM_MCD) {
            system_frame_scd(0);
        } else if ((system_hw & SYSTEM_PBC) == SYSTEM_MD) {
            system_frame_gen(0);
        } else {
            system_frame_sms(0);
        }

#ifdef PGEN_BENCHMARK
        pgen::benchmark::setCoreTime(pgen::benchmark::now() - coreStart);
#endif
        // video
        video->unlock();

        // audio
#ifdef PGEN_BENCHMARK
        const auto synthStart = pgen::benchmark::now();
#endif
        int samples = audio_update(sound_buffer);
#if 0
        int queued = audio->getSampleBufferQueued();
        int capacity = audio->getSampleBufferCapacity();
        if (samples + queued > capacity) {
            printf("WARNING: samples: %i, queued: %i, capacity: %i (fps: %i)\n",
                   samples, queued, capacity, vdp_pal ? 50 : 60);
        }
#endif
#ifdef PGEN_BENCHMARK
        const auto queueStart = pgen::benchmark::now();
#endif
        getAudio()->play(sound_buffer, samples,
                         vdp_pal ? Audio::SyncMode::LowLatency : Audio::SyncMode::Safe);
#ifdef PGEN_BENCHMARK
        pgen::benchmark::setAudioTime(queueStart - synthStart, pgen::benchmark::now() - queueStart);
        pgen::benchmark::recordOutput(sound_buffer, samples);
#endif
    }

    return UiEmu::onUpdate();
}

void PGENUiEmu::resizeVideo(bool isGameGear) {
    if (isGameGear) {
        video->setTextureRect({0, 0, 160, 144});
        video->setSize(160, 144);
        video->lock(&bitmap.data, &bitmap.pitch, {0, 0, 160, 144});
    } else {
        video->setTextureRect({0, 0, bitmap.viewport.w, bitmap.viewport.h});
        video->setSize((float) bitmap.viewport.w, (float) bitmap.viewport.h);
        video->lock(&bitmap.data, &bitmap.pitch, {0, 0, bitmap.viewport.w, bitmap.viewport.h});
    }
    video->updateScaling();
}

void PGENUiEmu::loadBios() {
    system_bios = 0;

    /* Genesis BOOT ROM support (2KB max) */
    const auto size = getUi()->getIo()->read(MD_BIOS, (char *) boot_rom, 0x800);
    if (size > 0) {
        /* check BOOT ROM */
        if (!memcmp((char *) (boot_rom + 0x120), "GENESIS OS", 10)) {
            /* mark Genesis BIOS as loaded */
            printf("GENESIS BOOT ROM LOADED\n");
            system_bios = SYSTEM_MD;
        }

        /* Byteswap ROM */
        for (int i = 0; i < 0x800; i += 2) {
            const auto temp = boot_rom[i];
            boot_rom[i] = boot_rom[i + 1];
            boot_rom[i + 1] = temp;
        }
    }
}

void PGENUiEmu::loadBram() {
    if (system_hw != SYSTEM_MCD) {
        return;
    }

    std::string ramPath = pMain->getIo()->getDataPath() + "rams/";
    size_t size = getUi()->getIo()->read(ramPath + Utility::removeExt(currentGame.path) + ".brm",
                                         (char *) scd.bram, 0x2000);
    if (size > 1) {
        /* update CRC */
        brm_crc[0] = crc32(0, scd.bram, 0x2000);
    } else {
        /* force internal backup RAM format (does not use previous region backup RAM) */
        scd.bram[0x1fff] = 0;
    }

    /* check if internal backup RAM is correctly formatted */
    if (memcmp(scd.bram + 0x2000 - 0x20, brm_format + 0x20, 0x20) != 0) {
        /* clear internal backup RAM */
        memset(scd.bram, 0x00, 0x2000 - 0x40);

        /* internal Backup RAM size fields */
        brm_format[0x10] = brm_format[0x12] = brm_format[0x14] = brm_format[0x16] = 0x00;
        brm_format[0x11] = brm_format[0x13] = brm_format[0x15] = brm_format[0x17] =
                                                                 (sizeof(scd.bram) / 64) - 3;

        /* format internal backup RAM */
        memcpy(scd.bram + 0x2000 - 0x40, brm_format, 0x40);

        /* clear CRC to force file saving (in case previous region backup RAM was also formatted) */
        brm_crc[0] = 0;
    }

    /* automatically load cartridge backup RAM (if enabled) */
    if (scd.cartridge.id) {
        // TODO: read chunks
        size = getUi()->getIo()->read(ramPath + CD_BRAM_CART, (char *) scd.cartridge.area, scd.cartridge.mask + 1);
        if (size == scd.cartridge.mask + 1) {
            brm_crc[1] = crc32(0, scd.cartridge.area, scd.cartridge.mask + 1);
        }

        /* check if cartridge backup RAM is correctly formatted */
        if (memcmp(scd.cartridge.area + scd.cartridge.mask + 1 - 0x20, brm_format + 0x20, 0x20) !=
            0) {
            /* clear cartridge backup RAM */
            memset(scd.cartridge.area, 0x00, scd.cartridge.mask + 1);

            /* Cartridge Backup RAM size fields */
            brm_format[0x10] = brm_format[0x12] = brm_format[0x14] = brm_format[0x16] =
                                                                     (((scd.cartridge.mask + 1) / 64) - 3) >> 8;
            brm_format[0x11] = brm_format[0x13] = brm_format[0x15] = brm_format[0x17] =
                                                                     (((scd.cartridge.mask + 1) / 64) - 3) & 0xff;

            /* format cartridge backup RAM */
            memcpy(scd.cartridge.area + scd.cartridge.mask + 1 - 0x40, brm_format, 0x40);
        }
    }
}

void PGENUiEmu::saveBram() {
    if (system_hw != SYSTEM_MCD) {
        return;
    }

    std::string ramPath = pMain->getIo()->getDataPath() + "rams/";

    /* verify that internal backup RAM has been modified */
    if (crc32(0, scd.bram, 0x2000) != brm_crc[0]) {
        /* check if it is correctly formatted before saving */
        if (!memcmp(scd.bram + 0x2000 - 0x20, brm_format + 0x20, 0x20)) {
            pMain->getIo()->write(ramPath + Utility::removeExt(currentGame.path) + ".brm",
                                  (const char *) scd.bram, 0x2000);
            /* update CRC */
            brm_crc[0] = crc32(0, scd.bram, 0x2000);
        }
    }

    /* verify that cartridge backup RAM has been modified */
    if (scd.cartridge.id && (crc32(0, scd.cartridge.area, scd.cartridge.mask + 1) != brm_crc[1])) {
        /* check if it is correctly formatted before saving */
        if (!memcmp(scd.cartridge.area + scd.cartridge.mask + 1 - 0x20, brm_format + 0x20, 0x20)) {
            pMain->getIo()->write(ramPath + CD_BRAM_CART, (const char *) scd.cartridge.area,
                                  scd.cartridge.mask + 1);
            /* update CRC */
            brm_crc[1] = crc32(0, scd.cartridge.area, scd.cartridge.mask + 1);
        }
    }
}

void PGENUiEmu::loadSram() {
    if (sram.on) {
        const auto ramPath = pMain->getIo()->getDataPath() + "rams/";
        const auto size = getUi()->getIo()->read(
            ramPath + Utility::removeExt(currentGame.path) + ".srm", (char *) sram.sram, 0x10000);
        if (size < 0x10000) {
            memset(sram.sram, 0x00, 0x10000);
        }
    }
}

void PGENUiEmu::saveSram() {
    if (sram.on) {
        std::string ramPath = pMain->getIo()->getDataPath() + "rams/";
        pMain->getIo()->write(ramPath + Utility::removeExt(currentGame.path) + ".srm",
                              (const char *) sram.sram, 0x10000);
    }
}
