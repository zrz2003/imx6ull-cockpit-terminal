cmake_minimum_required(VERSION 3.15)
project(demo4)

if(SIMULATOR_LINUX)
    add_compile_definitions(SIMULATOR_LINUX)
endif()

file(COPY res DESTINATION ${PROJECT_BINARY_DIR})

aux_source_directory(. SOURCES)
aux_source_directory(./ui UI_SOURCES)

add_executable(demo4 ${SOURCES} ${UI_SOURCES})

target_include_directories(demo4 PRIVATE
    ./
    ./res/
    ./ui/
    ./res/font/
    ./res/image/
    ./res/music/
    ${CMAKE_SOURCE_DIR}/lvgl
    ${CMAKE_SOURCE_DIR}/component/font
    ${CMAKE_SOURCE_DIR}/component/osal
    ${CMAKE_SOURCE_DIR}/component/net
    ${CMAKE_SOURCE_DIR}/component/player
    ${CMAKE_SOURCE_DIR}/component/xiaozhi
)

if(NOT DEFINED SDK_CURL_EXTRA_LIBS)
    set(SDK_CURL_EXTRA_LIBS ssl crypto nghttp2)
endif()

target_link_libraries(demo4 PRIVATE
    lvgl
    font
    osal
    player
    wifi
    xiaozhi
    http
    cjson
    curl
    ${SDK_CURL_EXTRA_LIBS}
    dl
)
