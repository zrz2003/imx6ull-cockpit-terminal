project(http)

aux_source_directory(./ SOURCE)

include_directories(http
    PRIVATE
    ./
    ${CMAKE_SOURCE_DIR}/component/osal
)

add_library(http STATIC ${SOURCE})

# curl 依赖的底层 TLS/HTTP2 库：
#   x86 仿真     -> openssl + nghttp2 (ssl/crypto/nghttp2)
#   imx6ull      -> mbedtls (mbedtls/mbedx509/mbedcrypto)
# 平台 CMakeLists.txt 通过缓存变量 SDK_CURL_EXTRA_LIBS 指定，未指定时保持原行为
if(NOT DEFINED SDK_CURL_EXTRA_LIBS)
    set(SDK_CURL_EXTRA_LIBS ssl crypto nghttp2)
endif()

target_link_libraries(http 
                cjson
                curl
                ${SDK_CURL_EXTRA_LIBS}
                dl
                osal
                )     
