#!/bin/bash

# 交叉编译工具链路径，改成你本机的路径
# imx6ull: .../arm-buildroot-linux-gnueabihf-gcc 所在目录
toolchain_path="/home/book/100ask_imx6ull-sdk/ToolChain/arm-buildroot-linux-gnueabihf_sdk-buildroot/bin"

function cue() {
    echo
    echo "Usage:"
    echo "  ./build.sh -linux    # 编译 PC(x86) 仿真版本"
    echo "  ./build.sh -imx6ull  # 编译 imx6ull 版本"
    echo "  ./build.sh -clean    # 删除编译目录"
    echo
}

while test $# -gt 0
do
  case "$1" in
  -linux)
    platform="linux"
    ;; 
  -imx6ull|-imx6)
    platform="imx6ull"
    ;;
  -clean)
    rm ./build/ -rf
    echo "clean project success"
    exit 0
    ;;
  -h)
    cue
    exit 0
    ;;
  *)
  esac
  shift
done

if [ ! -d ./build ]; then
    mkdir build
fi

if [ -z ${platform} ]; 
then
    cue
    exit 0
fi

if [ ${platform} == "linux" ];
then
    echo "build linux app"
    cd build
    cmake .. -DCMAKE_TOOLCHAIN_FILE=platform/x86linux/linux.cmake -DSIMULATOR_LINUX=${platform}
    make -j16
    exit 0
fi

if [ ${platform} == "imx6ull" ];
then
    echo "build imx6ull app"
    if [ ! -x "${toolchain_path}/arm-buildroot-linux-gnueabihf-gcc" ]; then
        echo "找不到交叉编译器: ${toolchain_path}/arm-buildroot-linux-gnueabihf-gcc"
        echo "请修改 build.sh 里的 toolchain_path 为你本机的工具链路径"
        exit 1
    fi
    cd build
    cmake .. -DCMAKE_TOOLCHAIN_FILE=platform/imx6ull/imx6ull.cmake \
             -DTOOLCHAIN_PATH="${toolchain_path}" \
             -DIMX6ULL=ON
    make -j16
    exit 0
fi
