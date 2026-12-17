project(wifi)

aux_source_directory(./ SOURCE)
aux_source_directory(./osal SOURCE)
aux_source_directory(./utils SOURCE)

# 板子上有没有 libwpa_client：
#   默认有（板端文件系统自带），直接链接；
#   平台可以在 CMakeLists 里 set(SDK_HAS_WPA_CLIENT OFF CACHE INTERNAL "")
#   表示没有，这时改用组件自带的 socket 实现 port/wpa_ctrl_client.c
if(DEFINED SDK_HAS_WPA_CLIENT AND NOT SDK_HAS_WPA_CLIENT)
    message(STATUS "wifi: 使用组件内的 wpa_ctrl socket 实现")
    list(APPEND SOURCE ${CMAKE_CURRENT_LIST_DIR}/port/wpa_ctrl_client.c)
    set(WIFI_WPA_LIBS "")
else()
    set(WIFI_WPA_LIBS wpa_client)
endif()

include_directories(wifi PUBLIC
                            .
                            ./osal
                            ./utils
                            ${CMAKE_SOURCE_DIR}/component/osal
                            )


add_library(wifi STATIC ${SOURCE})

link_directories(./libs)

target_link_libraries(wifi ${WIFI_WPA_LIBS} osal)
