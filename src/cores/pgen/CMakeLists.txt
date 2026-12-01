cmake_minimum_required(VERSION 3.10)
#set(CMAKE_VERBOSE_MAKEFILE ON)

project(pgen)

set(OPTION_CHD ON CACHE STRING "build with CHD support")

##################
# GENESIS PLUS GX
##################
set(GENESIS_INC
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/cart_hw
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/cart_hw/svp
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/cd_hw
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/debug
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/input_hw
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/m68k
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/ntsc
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/sound
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/z80
)

file(GLOB GENESIS_SRC
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/*c*
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/cart_hw/*c*
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/cart_hw/svp/*c*
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/cd_hw/*.c*
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/debug/*c*
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/input_hw/*c*
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/m68k/*c*
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/ntsc/*c*
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/sound/*c*
        ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/z80/*c*
)

set(GENESIS_CFLAGS
        -DUSE_16BPP_RENDERING
        -DHAVE_YM3438_CORE -DHAVE_OPLL_CORE
        -DLSB_FIRST -DMAXROMSIZE=33554432
        -D__PGEN__ -D__PEMU_VERSION_MAJOR__=${VERSION_MAJOR} -D__PEMU_VERSION_MINOR__=${VERSION_MINOR}
)

if (OPTION_CHD)
    list(APPEND GENESIS_INC
            ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/cd_hw/libchdr/src
            ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/cd_hw/libchdr/deps/libFLAC/include
            ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/cd_hw/libchdr/deps/lzma
    )
    file(GLOB CHD_SRC ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/cd_hw/libchdr/src/*.c)
    file(GLOB FLAC_SRC ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/cd_hw/libchdr/deps/libFLAC/*.c)
    file(GLOB LZMA_SRC ${CMAKE_SOURCE_DIR}/external/cores/Genesis-Plus-GX/core/cd_hw/libchdr/deps/lzma/*.c)
    list(APPEND GENESIS_SRC ${CHD_SRC} ${FLAC_SRC} ${LZMA_SRC})
    list(APPEND GENESIS_CFLAGS
            -DUSE_LIBCHDR -DPACKAGE_VERSION=\"1.3.2\"
            -DFLAC_API_EXPORTS -DFLAC__HAS_OGG=0
            -DHAVE_LROUND -DHAVE_STDINT_H -D_7ZIP_ST)
endif ()

##############
# pgen
##############
set(PGEN_INC sources)
file(GLOB PGEN_SRC sources/*.c*)
list(APPEND PGEN_SRC ../main.cpp)

#####################
# PLATORM SPECIFIC
#####################
if (PLATFORM_VITA)
    #####################
    # PS VITA PLATORM
    #####################
    set(TITLE_ID "PGEN00001" CACHE STRING "" FORCE)
    list(APPEND PGEN_INC)
    list(APPEND PGEN_SRC)
    list(APPEND PGEN_CFLAGS)
    list(APPEND PGEN_LDFLAGS)
elseif (PLATFORM_PS4)
    set(PS4_PKG_TITLE "pGEN - Portable Genesis Plus GX")
    set(PS4_PKG_TITLE_ID "PGEN00001")
    set(PS4_PKG_VERSION "${VERSION_MAJOR}.${VERSION_MINOR}")
    list(APPEND GENESIS_CFLAGS -DHAVE_SYS_PARAM_H)
elseif (PLATFORM_PS5)
    #####################
    # PS5 PLATORM
    #####################
    list(APPEND GENESIS_CFLAGS -Dflac_min=MIN -Dflac_max=MAX)
elseif (PLATFORM_SWITCH)
    #####################
    # SWITCH PLATORM
    #####################
    list(APPEND PGEN_SRC)
    list(APPEND PGEN_CFLAGS)
elseif (PLATFORM_3DS)
elseif (PLATFORM_LINUX OR PLATFORM_WINDOWS)
    #####################
    # SDL2 PLATORM
    #####################
    list(APPEND PGEN_CFLAGS)
elseif (PLATFORM_ANDROID)
    #####################
    # ANDROID PLATORM
    #####################
    if (ANDROID_ABI STREQUAL armeabi-v7a)
        list(APPEND PGEN_CFLAGS -marm -mcpu=cortex-a7 -mfpu=neon
                -ffunction-sections -fomit-frame-pointer) # fix crash with release optimizations
    endif ()
    list(APPEND GENESIS_CFLAGS -DHAVE_SYS_PARAM_H)
endif (PLATFORM_VITA)

#####################
# pgen executable
#####################
# add main executable (elf)
add_executable(${PROJECT_NAME} ${PGEN_SRC} ${GENESIS_SRC})
target_include_directories(${PROJECT_NAME} PRIVATE ${PGEN_INC} ${GENESIS_INC})
target_compile_options(${PROJECT_NAME} PRIVATE ${GENESIS_CFLAGS} ${PGEN_CFLAGS})
target_link_libraries(${PROJECT_NAME} cross2dui ${GENESIS_LDFLAGS} ${PGEN_LDFLAGS})

option(OPTION_PGEN_BENCHMARK "Record a fixed-length performance trace on Vita" OFF)
option(OPTION_PGEN_CORE_PROFILE "Sample Genesis core subsystems in the Vita benchmark" OFF)
if (PLATFORM_VITA AND OPTION_PGEN_BENCHMARK)
    target_compile_definitions(${PROJECT_NAME} PRIVATE PGEN_BENCHMARK)
    target_link_options(${PROJECT_NAME} PRIVATE
            -Wl,--wrap=vita2d_start_drawing
            -Wl,--wrap=vita2d_end_drawing
            -Wl,--wrap=vita2d_wait_rendering_done
            -Wl,--wrap=vita2d_swap_buffers
            -Wl,--wrap=SDL_OpenAudioDevice)
    if (OPTION_CHD)
        target_link_options(${PROJECT_NAME} PRIVATE -Wl,--wrap=chd_read)
    endif ()
    if (OPTION_PGEN_CORE_PROFILE)
        target_compile_definitions(${PROJECT_NAME} PRIVATE PGEN_CORE_PROFILE)
        target_link_options(${PROJECT_NAME} PRIVATE
                -Wl,--wrap=m68k_run -Wl,--wrap=s68k_run
                -Wl,--wrap=ssp1601_run -Wl,--wrap=render_line)
    endif ()
endif ()

# include libcross2d targets
include(${CMAKE_SOURCE_DIR}/external/libcross2d/cmake/targets.cmake)

# add common skin data
add_custom_target(${PROJECT_NAME}.data.skin
        COMMAND ${CMAKE_COMMAND} -D SRC=${CMAKE_SOURCE_DIR}/data/common/datadir -D DST=${CMAKE_CURRENT_BINARY_DIR}/data_datadir -P ${CMAKE_SOURCE_DIR}/external/libcross2d/cmake/copy_custom.cmake
        COMMAND ${CMAKE_COMMAND} -D SRC=${CMAKE_SOURCE_DIR}/data/${TARGET_PLATFORM}/datadir -D DST=${CMAKE_CURRENT_BINARY_DIR}/data_datadir -P ${CMAKE_SOURCE_DIR}/external/libcross2d/cmake/copy_custom.cmake
        COMMAND ${CMAKE_COMMAND} -D SRC=${CMAKE_SOURCE_DIR}/data/common/romfs -D DST=${CMAKE_CURRENT_BINARY_DIR}/data_romfs -P ${CMAKE_SOURCE_DIR}/external/libcross2d/cmake/copy_custom.cmake
        COMMAND ${CMAKE_COMMAND} -D SRC=${CMAKE_SOURCE_DIR}/data/${TARGET_PLATFORM}/romfs -D DST=${CMAKE_CURRENT_BINARY_DIR}/data_romfs -P ${CMAKE_SOURCE_DIR}/external/libcross2d/cmake/copy_custom.cmake
)
add_dependencies(${PROJECT_NAME}.data.skin ${PROJECT_NAME}.data)
add_dependencies(${PROJECT_NAME} ${PROJECT_NAME}.data.skin)
