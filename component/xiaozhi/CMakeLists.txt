# component/xiaozhi -- Xiaozhi voice assistant used by app.

if(NOT DEFINED XZ_ENABLE_AUDIO)
    if(IMX6ULL)
        set(XZ_ENABLE_AUDIO ON)
    else()
        set(XZ_ENABLE_AUDIO OFF)
    endif()
endif()

option(XZ_ENABLE_TLS "Enable wss:// (needs libssl/libcrypto)" ON)

if(XZ_ENABLE_AUDIO AND NOT CMAKE_CROSSCOMPILING)
    find_library(XZ_ASOUND_LIB NAMES asound)
    find_library(XZ_OPUS_LIB NAMES opus)
    find_path(XZ_ALSA_INCLUDE_DIR alsa/asoundlib.h)
    find_path(XZ_OPUS_INCLUDE_DIR opus/opus.h)
    if(NOT XZ_ASOUND_LIB OR NOT XZ_OPUS_LIB OR
       NOT XZ_ALSA_INCLUDE_DIR OR NOT XZ_OPUS_INCLUDE_DIR)
        message(WARNING
            "libasound/libopus not found, audio disabled.\n"
            "  Ubuntu: sudo apt install libasound2-dev libopus-dev\n"
            "  Force enable: -DXZ_ENABLE_AUDIO=ON")
        set(XZ_ENABLE_AUDIO OFF)
    endif()
endif()

set(XZ_SOURCES
    xz_voice.c
    xz_ota.c
    xz_ws.c
    xz_json.c
    xz_util.c
    xz_device.c
    xz_mcp.c
    xz_protocol.c
    xz_vad.c
)

if(XZ_ENABLE_AUDIO)
    list(APPEND XZ_SOURCES xz_audio.c)
endif()

add_library(xiaozhi STATIC ${XZ_SOURCES})

target_include_directories(xiaozhi PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(xiaozhi PUBLIC pthread)
target_compile_definitions(xiaozhi PRIVATE XZ_EMBEDDED)

if(XZ_ENABLE_TLS)
    target_compile_definitions(xiaozhi PUBLIC WS_TLS)
    target_link_libraries(xiaozhi PRIVATE ssl crypto)
endif()

if(XZ_ENABLE_AUDIO)
    target_compile_definitions(xiaozhi PUBLIC XZ_ENABLE_AUDIO)
    target_link_libraries(xiaozhi PUBLIC asound opus)
    if(NOT CMAKE_CROSSCOMPILING)
        target_include_directories(xiaozhi PRIVATE
            ${XZ_ALSA_INCLUDE_DIR} ${XZ_OPUS_INCLUDE_DIR})
    endif()
endif()

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(xiaozhi PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
