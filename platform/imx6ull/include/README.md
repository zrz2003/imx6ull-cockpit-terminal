# platform/imx6ull/include —— 编译期头文件

这里放的是 `component/net`（curl、cJSON）和 `component/font` / LVGL FreeType
（freetype）需要的头文件，编译时通过 `imx6ull.cmake` 里的
`-I platform/imx6ull/include` 引入。

当前内容是从 x86 仿真目录（`platform/x86linux/include`）同步过来的**通用头文件**，
本身与体系结构无关，可以先用它把代码编过。但要注意：

* 如果你用 `scripts/build_deps_imx6ull.sh` 编译了自己的库，脚本会把对应版本的头文件
  覆盖到这里，保持与库版本一致；
* 如果你自己替换了 `../lib` 里的库，**头文件也要一起换成同一版本**，
  否则可能出现“编译通过、运行崩溃”的问题。

目录结构：

```
include/
├── ft2build.h          # freetype 入口头
├── freetype/           # freetype 头文件
├── curl/               # libcurl 头文件
└── cJSON/cJSON.h       # cJSON 头文件
```
