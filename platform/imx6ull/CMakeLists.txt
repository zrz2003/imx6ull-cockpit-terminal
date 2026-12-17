cmake_minimum_required(VERSION 3.15)

# ---------------------------------------------------------------------------
# 平台库目录：platform/imx6ull/lib
# 里面放交叉编译好的 .a / .so（freetype、curl、cJSON、mbedTLS ...）
# 生成方法见 lib/README.md
# ---------------------------------------------------------------------------

# ---------------------------------------------------------------------------
# curl 的底层加密库在 imx6ull 上使用 mbedTLS（交叉编译简单、体积小）。
# 通过缓存变量把实际要链接的库名传给 component/net 和 app，
# 这样那两个 CMakeLists.txt 不用为每个平台写分支。
#
# 如果你给 imx6ull 编的是 openssl 版本的 curl，把下面改成 "ssl;crypto;nghttp2"
# ---------------------------------------------------------------------------
set(SDK_CURL_EXTRA_LIBS "mbedtls;mbedx509;mbedcrypto" CACHE INTERNAL "curl 依赖的 TLS 库")

# ---------------------------------------------------------------------------
# imx6ull 的 buildroot 文件系统里通常没有 libwpa_client.so，
# 让 wifi 组件使用自带的 socket 实现（component/wifi/port/wpa_ctrl_client.c）
# 如果板子上确实有 libwpa_client，把这行改成 ON 即可
# ---------------------------------------------------------------------------
set(SDK_HAS_WPA_CLIENT OFF CACHE INTERNAL "板子上是否有 libwpa_client")

# ---------------------------------------------------------------------------
# 配置阶段先检查一下第三方库是否齐全，缺了直接给出明确提示，
# 免得等到链接时才报 cannot find -lxxx
# ---------------------------------------------------------------------------
set(IMX6ULL_REQUIRED_LIBS freetype cjson curl mbedtls mbedx509 mbedcrypto z)
set(IMX6ULL_MISSING_LIBS "")
foreach(lib ${IMX6ULL_REQUIRED_LIBS})
    if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/lib/lib${lib}.a
       AND NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/lib/lib${lib}.so)
        list(APPEND IMX6ULL_MISSING_LIBS ${lib})
    endif()
endforeach()
if(IMX6ULL_MISSING_LIBS)
    message(WARNING
        "platform/imx6ull/lib 缺少库: ${IMX6ULL_MISSING_LIBS}\n"
        "请先在编译机上执行:  ./scripts/build_deps_imx6ull.sh\n"
        "或者把已交叉编译好的库拷贝到 platform/imx6ull/lib/ 下"
        "（说明见 platform/imx6ull/lib/README.md）")
endif()

add_subdirectory(src)
