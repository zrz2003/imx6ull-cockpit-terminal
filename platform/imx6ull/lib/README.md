# platform/imx6ull/lib —— imx6ull 用的交叉编译库放这里

这个目录里需要放 **用 imx6ull 工具链（arm-buildroot-linux-gnueabihf）编译出来的**
第三方库，编译 imx6ull 版本时 `imx6ull.cmake` 会自动 `-L` 这个目录。

## 需要哪些库

| 库 | 谁在用 | 文件名示例 |
| --- | --- | --- |
| freetype | `component/font` + LVGL 字体渲染 | `libfreetype.a` / `libfreetype.so` |
| cJSON | `component/net` 解析天气 JSON | `libcjson.a` |
| curl | `component/net` 发 HTTP(S) 请求 | `libcurl.a` |
| mbedTLS | curl 的 TLS 后端（`platform/imx6ull/CMakeLists.txt` 里的 `SDK_CURL_EXTRA_LIBS`） | `libmbedtls.a` `libmbedx509.a` `libmbedcrypto.a` |
| zlib | freetype / curl 的压缩支持 | `libz.a` |

> 如果你给 imx6ull 编的是 **openssl 版 curl**，把
> `platform/imx6ull/CMakeLists.txt` 里的 `SDK_CURL_EXTRA_LIBS` 改成
> `"ssl;crypto;nghttp2"`，然后这里放 `libssl.a` `libcrypto.a` `libnghttp2.a` 即可。

## 怎么生成

在 Linux 编译机上（有工具链的那台）执行：

```bash
cd <sdk 根目录>
# 如果工具链不在 build.sh 里写的那个路径，先导出：
export TOOLCHAIN_PATH=/path/to/arm-buildroot-linux-gnueabihf_sdk-buildroot/bin
./scripts/build_deps_imx6ull.sh
```

脚本会自动下载源码、交叉编译，并把 `lib/*.a` 和 `include/` 头文件放到本平台目录下。
执行完看到这里的 `lib` 里有上面表格里的库，就可以 `./build.sh -imx6ull` 了。

## 我自己已经有库怎么办

直接拷进来即可，注意两点：

1. **必须是用 arm 工具链编出来的**（`file libcurl.a` 能看到 `ARM` 字样），
   x86 的 `.a/.so` 链接时会报 `file format not recognized` 或 `incompatible`；
2. 头文件放在 `../include` 下（freetype 的 `ft2build.h` 在 `include/ft2build.h`）。
