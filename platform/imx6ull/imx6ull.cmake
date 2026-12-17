# ############################################################################
# i.MX6ULL 交叉编译配置
#
# 工具链：100ASK_IMX6ULL SDK / buildroot （arm-buildroot-linux-gnueabihf-*）
# 编译器路径由 build.sh 里的 toolchain_path 通过 -DTOOLCHAIN_PATH 传入，
# 一般不需要修改本文件。
# ############################################################################

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR arm)

# 兜底：如果忘记传 TOOLCHAIN_PATH，就用 100ASK 默认安装路径
if(NOT TOOLCHAIN_PATH)
    set(TOOLCHAIN_PATH "/home/book/100ask_imx6ull-sdk/ToolChain/arm-buildroot-linux-gnueabihf_sdk-buildroot/bin")
    message("TOOLCHAIN_PATH 未指定，使用默认路径: ${TOOLCHAIN_PATH}")
endif()

set(CMAKE_C_COMPILER   ${TOOLCHAIN_PATH}/arm-buildroot-linux-gnueabihf-gcc)
set(CMAKE_CXX_COMPILER ${TOOLCHAIN_PATH}/arm-buildroot-linux-gnueabihf-g++)

# ---------------------------------------------------------------------------
# 链接选项
# platform/imx6ull/lib 里放交叉编译好的第三方库（见 lib/README.md）
# ---------------------------------------------------------------------------
add_link_options(-L${CMAKE_CURRENT_LIST_DIR}/lib)
add_link_options(-lpthread -lfreetype -lrt -ldl -lm -lz)
add_link_options(-fPIC -rdynamic -Wl,-znow -Wl,-zrelro -Wl,--gc-sections)
add_link_options(-g -funwind-tables)

# ---------------------------------------------------------------------------
# 编译选项
# ---------------------------------------------------------------------------
add_compile_options(-I${CMAKE_CURRENT_LIST_DIR}/src/porting)   # lv_conf.h / port_conf.h
add_compile_options(-I${CMAKE_CURRENT_LIST_DIR}/include)       # freetype / curl / cJSON 头文件
add_compile_options(-I${CMAKE_CURRENT_LIST_DIR}/include/freetype)
add_compile_options(-I${CMAKE_SOURCE_DIR})

# i.MX6ULL 是 Cortex-A7 + NEON(VFPv4-D16)
# 想单步调试可以把 -O2 改成 -O0
add_compile_options(-march=armv7-a -mtune=cortex-a7 -mfpu=neon -mfloat-abi=hard)
add_compile_options(-O2 -g -funwind-tables -ffunction-sections -fdata-sections)

# 关闭以规避老版本 gcc 对 arm 的严格别名优化问题（LVGL 里大量指针转换）
add_compile_options(-fno-strict-aliasing)

# ---------------------------------------------------------------------------
# 平台标识：wifi 组件（wpa_conf.h）等模块据此选择 imx6ull 的默认路径
# ---------------------------------------------------------------------------
add_compile_definitions(IMX6ULL_PLATFORM)
