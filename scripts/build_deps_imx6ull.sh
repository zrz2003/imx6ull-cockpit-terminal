#!/bin/bash
# ============================================================================
# 交叉编译 i.MX6ULL 需要的第三方库
#
#   产物目录：platform/imx6ull/lib  +  platform/imx6ull/include
#
#   包含：zlib、cJSON、freetype、mbedTLS、curl
#
# 用法（在 Linux 编译机上，需要能联网下载源码）：
#   export TOOLCHAIN_PATH=/home/book/100ask_imx6ull-sdk/ToolChain/arm-buildroot-linux-gnueabihf_sdk-buildroot/bin
#   ./scripts/build_deps_imx6ull.sh
#
# 可选环境变量：
#   TOOLCHAIN_PATH  交叉工具链 bin 目录（必填，或用 build.sh 里的默认值）
#   WORK_DIR        源码下载/编译目录，默认 <sdk>/build_deps
#   JOBS            并行编译数，默认 CPU 核数
#   VER_ZLIB / VER_CJSON / VER_FREETYPE / VER_MBEDTLS / VER_CURL  版本号
#
# 脚本是“幂等”的：已经存在的压缩包不会再下载，重复执行只会重新编译。
# ============================================================================

set -e

SDK_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PREFIX="${SDK_DIR}/platform/imx6ull"
WORK_DIR="${WORK_DIR:-${SDK_DIR}/build_deps}"
JOBS="${JOBS:-$(nproc)}"

CROSS=arm-buildroot-linux-gnueabihf
TOOLCHAIN_PATH="${TOOLCHAIN_PATH:-/home/book/100ask_imx6ull-sdk/ToolChain/arm-buildroot-linux-gnueabihf_sdk-buildroot/bin}"

VER_ZLIB="${VER_ZLIB:-1.3.1}"
VER_CJSON="${VER_CJSON:-1.7.18}"
VER_FREETYPE="${VER_FREETYPE:-2.13.2}"
VER_MBEDTLS="${VER_MBEDTLS:-2.28.8}"
VER_CURL="${VER_CURL:-8.5.0}"

# ---------------------------------------------------------------------------
# 环境检查
# ---------------------------------------------------------------------------
if [ ! -x "${TOOLCHAIN_PATH}/${CROSS}-gcc" ]; then
    echo "错误：找不到交叉编译器 ${TOOLCHAIN_PATH}/${CROSS}-gcc"
    echo "请先执行：export TOOLCHAIN_PATH=<工具链 bin 目录>"
    exit 1
fi

for tool in curl tar make; do
    if ! command -v "${tool}" > /dev/null 2>&1; then
        echo "错误：缺少命令 ${tool}，请先安装"
        exit 1
    fi
done
if ! command -v cmake > /dev/null 2>&1; then
    echo "错误：缺少 cmake（mbedTLS 用 cmake 编译），请先安装 cmake"
    exit 1
fi

export PATH="${TOOLCHAIN_PATH}:${PATH}"
export CC="${CROSS}-gcc"
export CXX="${CROSS}-g++"
export AR="${CROSS}-ar"
export AS="${CROSS}-as"
export LD="${CROSS}-ld"
export NM="${CROSS}-nm"
export RANLIB="${CROSS}-ranlib"
export STRIP="${CROSS}-strip"
export CFLAGS="-march=armv7-a -mtune=cortex-a7 -mfpu=neon -mfloat-abi=hard -O2 -fPIC"
export LDFLAGS="-march=armv7-a -mfpu=neon -mfloat-abi=hard"

SRC_DIR="${WORK_DIR}/src"
mkdir -p "${SRC_DIR}" "${PREFIX}/lib" "${PREFIX}/include"

echo "=============================================================="
echo "工具链   : ${TOOLCHAIN_PATH}/${CROSS}-gcc"
echo "安装前缀 : ${PREFIX}"
echo "源码目录 : ${SRC_DIR}"
echo "并行数   : ${JOBS}"
echo "=============================================================="

download()   # $1=本地文件名  $2、$3...=候选下载地址（按顺序尝试，任意一个成功即可）
{
    local out_name="$1"
    shift
    local out="${SRC_DIR}/${out_name}"

    if [ -f "${out}" ]; then
        echo "  [已存在] ${out_name}"
        return 0
    fi

    local url
    for url in "$@"; do
        echo "  [下载] ${url}"
        if curl -fL --retry 2 --connect-timeout 20 -o "${out}.part" "${url}"; then
            mv -f "${out}.part" "${out}"
            return 0
        fi
        rm -f "${out}.part"
        echo "  [失败] 换下一个镜像..."
    done

    echo ""
    echo "错误：${out_name} 所有下载地址都失败了。"
    echo "可以自己用浏览器下载，然后放到这个位置："
    echo "    ${out}"
    echo "放好后重新执行本脚本即可（检测到文件已存在会跳过下载）。"
    exit 1
}

# ---------------------------------------------------------------------------
# 1. zlib
# 注意：zlib 官网根目录只放最新版，旧版本在 fossils/ 目录下，所以两个地址都试
# ---------------------------------------------------------------------------
build_zlib()
{
    echo ">>> 编译 zlib ${VER_ZLIB}"
    cd "${SRC_DIR}"
    download "zlib-${VER_ZLIB}.tar.gz" \
             "https://zlib.net/fossils/zlib-${VER_ZLIB}.tar.gz" \
             "https://github.com/madler/zlib/archive/refs/tags/v${VER_ZLIB}.tar.gz"

    rm -rf "zlib-${VER_ZLIB}"
    tar xf "zlib-${VER_ZLIB}.tar.gz"
    cd "zlib-${VER_ZLIB}"

    CHOST=${CROSS} ./configure --prefix="${PREFIX}"
    make -j"${JOBS}"
    make install
}

# ---------------------------------------------------------------------------
# 2. cJSON（只有一个 .c，直接编成静态库）
# ---------------------------------------------------------------------------
build_cjson()
{
    echo ">>> 编译 cJSON ${VER_CJSON}"
    cd "${SRC_DIR}"
    download "cJSON-${VER_CJSON}.tar.gz" \
             "https://github.com/DaveGamble/cJSON/archive/refs/tags/v${VER_CJSON}.tar.gz" \
             "https://codeload.github.com/DaveGamble/cJSON/tar.gz/refs/tags/v${VER_CJSON}"

    rm -rf "cJSON-${VER_CJSON}"
    tar xf "cJSON-${VER_CJSON}.tar.gz"
    cd "cJSON-${VER_CJSON}"

    ${CC} ${CFLAGS} -c cJSON.c -o cJSON.o
    ${AR} rcs "${PREFIX}/lib/libcjson.a" cJSON.o

    mkdir -p "${PREFIX}/include/cJSON"
    cp cJSON.h "${PREFIX}/include/cJSON/"
}

# ---------------------------------------------------------------------------
# 3. freetype（只保留最基础功能，不依赖 png/bzip2/brotli/harfbuzz）
# ---------------------------------------------------------------------------
build_freetype()
{
    echo ">>> 编译 freetype ${VER_FREETYPE}"
    cd "${SRC_DIR}"
    download "freetype-${VER_FREETYPE}.tar.gz" \
             "https://download.savannah.gnu.org/releases/freetype/freetype-${VER_FREETYPE}.tar.gz" \
             "https://downloads.sourceforge.net/project/freetype/freetype/${VER_FREETYPE}/freetype-${VER_FREETYPE}.tar.gz"

    rm -rf "freetype-${VER_FREETYPE}"
    tar xf "freetype-${VER_FREETYPE}.tar.gz"
    cd "freetype-${VER_FREETYPE}"

    ./configure --host="${CROSS}" --prefix="${PREFIX}" \
                --enable-static --disable-shared \
                --without-harfbuzz --without-brotli --without-bzip2 --without-png
    make -j"${JOBS}"
    make install

    # freetype 默认把 ft2build.h 装到 include/freetype2/，这里平铺一份，
    # 与 platform/imx6ull/include 的目录结构保持一致
    cp -rf "${PREFIX}"/include/freetype2/* "${PREFIX}/include/"
}

# ---------------------------------------------------------------------------
# 4. mbedTLS（curl 的 TLS 后端，比 openssl 好编译）
# ---------------------------------------------------------------------------
build_mbedtls()
{
    echo ">>> 编译 mbedTLS ${VER_MBEDTLS}"
    cd "${SRC_DIR}"
    download "mbedtls-${VER_MBEDTLS}.tar.gz" \
             "https://github.com/Mbed-TLS/mbedtls/archive/refs/tags/mbedtls-${VER_MBEDTLS}.tar.gz" \
             "https://codeload.github.com/Mbed-TLS/mbedtls/tar.gz/refs/tags/mbedtls-${VER_MBEDTLS}"

    rm -rf "mbedtls-mbedtls-${VER_MBEDTLS}"
    tar xf "mbedtls-${VER_MBEDTLS}.tar.gz"
    cd "mbedtls-mbedtls-${VER_MBEDTLS}"

    rm -rf build
    mkdir build
    cd build

    cmake .. \
        -DCMAKE_SYSTEM_NAME=Linux \
        -DCMAKE_SYSTEM_PROCESSOR=arm \
        -DCMAKE_C_COMPILER="${CC}" \
        -DCMAKE_CXX_COMPILER="${CXX}" \
        -DCMAKE_C_FLAGS="${CFLAGS}" \
        -DCMAKE_INSTALL_PREFIX="${PREFIX}" \
        -DCMAKE_BUILD_TYPE=Release \
        -DENABLE_TESTING=OFF \
        -DENABLE_PROGRAMS=OFF \
        -DUSE_SHARED_MBEDTLS_LIBRARY=OFF \
        -DUSE_STATIC_MBEDTLS_LIBRARY=ON
    make -j"${JOBS}"
    make install
}

# ---------------------------------------------------------------------------
# 5. curl（mbedTLS + zlib，HTTP/2 关掉）
# ---------------------------------------------------------------------------
build_curl()
{
    echo ">>> 编译 curl ${VER_CURL}"
    cd "${SRC_DIR}"
    download "curl-${VER_CURL}.tar.gz" \
             "https://curl.se/download/curl-${VER_CURL}.tar.gz" \
             "https://github.com/curl/curl/releases/download/curl-${VER_CURL//./_}/curl-${VER_CURL}.tar.gz"

    rm -rf "curl-${VER_CURL}"
    tar xf "curl-${VER_CURL}.tar.gz"
    cd "curl-${VER_CURL}"

    # 让 configure 能找前面装好的 mbedtls / zlib
    export CPPFLAGS="-I${PREFIX}/include"
    export LDFLAGS="${LDFLAGS} -L${PREFIX}/lib"

    # 注意 1：curl >= 7.86 的 configure 不允许 --without-ssl 和 --with-mbedtls 同时出现
    # （会报 "--without-ssl has been set together with an explicit option to use
    #   an ssl library ... Since these are conflicting parameters"），
    # 所以这里只写 --with-mbedtls，不要写 --without-ssl。
    #
    # 注意 2：下面这一串 --without-xxx 不能省。
    # curl 的 configure 会在交叉工具链的 sysroot 里“自动发现”这些可选库的头文件，
    # 从而把它们编进 libcurl.a，但链接我们的程序时并没有这些库，就会报
    #   undefined reference to `RTMP_SetupURL'（librtmp）
    #   undefined reference to `psl_builtin'（libpsl）之类。
    # 这些功能都用不上，明确关掉最稳。
    ./configure --host="${CROSS}" --prefix="${PREFIX}" \
                --with-mbedtls="${PREFIX}" \
                --with-zlib="${PREFIX}" \
                --without-librtmp \
                --without-libpsl \
                --without-libidn2 \
                --without-nghttp2 \
                --without-zstd \
                --without-brotli \
                --without-libssh2 \
                --without-libssh \
                --disable-ldap --disable-ldaps \
                --disable-rtsp --disable-dict --disable-telnet --disable-tftp \
                --disable-pop3 --disable-imap --disable-smtp --disable-gopher \
                --disable-mqtt --disable-manual \
                --enable-static --disable-shared
    make -j"${JOBS}"
    make install
}

# ---------------------------------------------------------------------------
# 按需执行（想跳过某个库就注释掉对应行）
# ---------------------------------------------------------------------------
build_zlib
build_cjson
build_freetype
build_mbedtls
build_curl

echo
echo "=============================================================="
echo "完成，platform/imx6ull/lib 内容："
ls -l "${PREFIX}/lib" || true
echo
echo "接下来执行："
echo "  cd ${SDK_DIR}"
echo "  ./build.sh -clean && ./build.sh -imx6ull"
echo "=============================================================="
