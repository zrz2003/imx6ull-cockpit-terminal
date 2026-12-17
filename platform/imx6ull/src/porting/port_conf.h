#ifndef _PORT_CONFIG_H_
#define _PORT_CONFIG_H_

/* ==========================================================================
 * i.MX6ULL 平台配置
 * 大部分情况只需要改这个文件，改完 ./build.sh -clean 再重新编译
 * ========================================================================== */

/* --------------------------------------------------------------------------
 * 一、屏幕（和 x86 仿真保持一致：1024 x 600）
 * ------------------------------------------------------------------------ */
#define DISP_HOR_RES        1024
#define DISP_VER_RES        600

/* 帧缓冲设备节点，imx6ull 上一般是 /dev/fb0（用 `cat /proc/fb` 确认） */
#define FBDEV_PATH          "/dev/fb0"

/* --------------------------------------------------------------------------
 * 二、触摸屏（evdev）
 * 用 `cat /proc/bus/input/devices` 或 `evtest` 确认事件号，
 * 100ASK_IMX6ULL 7 寸屏一般是 event1。
 * ------------------------------------------------------------------------ */
#define EVDEV_PATH          "/dev/input/event1"

/* 1: 按触摸屏上报的 ABS_X/ABS_Y 范围自动缩放到屏幕分辨率
 *    （电阻屏常见 0~4095 或 0~1023，屏幕 0~1023/0~599）
 * 0: 直接把上报值当屏幕坐标用 */
#define INDEV_SCALE_TO_SCREEN   0

/* 触摸坐标方向修正：如果点屏幕左边、光标跑到右边，就把对应项改成 1 */
#define INDEV_SWAP_XY       0   /* 1: 交换 X/Y（屏幕和触摸方向转了 90 度时用） */
#define INDEV_MIRROR_X      0   /* 1: X 轴镜像 */
#define INDEV_MIRROR_Y      0   /* 1: Y 轴镜像 */

/* --------------------------------------------------------------------------
 * 三、背光
 * 亮度节点优先用 /sys/class/backlight/<名字>/brightness
 * 不知道名字就保持 "backlight"，程序会自动在 /sys/class/backlight 下找第一个
 * ------------------------------------------------------------------------ */
#define BACKLIGHT_NAME      "backlight"

/* --------------------------------------------------------------------------
 * 四、音频（wm8960）
 * 音量和静音通过 amixer 控制，控件名可以在板子上执行下面命令确认：
 *     amixer -c 0 scontrols      # 列出所有控件
 *     amixer -c 0 sget 'Playback' 
 * ------------------------------------------------------------------------ */
#define AUDIO_MIXER_CARD        "0"                 /* amixer -c 0 ... 里的声卡号 */
#define AUDIO_VOLUME_CTRL       "Playback Volume"   /* 主音量控件名 */
#define AUDIO_OUTPUT_CTRL       "Headphone"         /* 输出通道开关控件，不需要就留 "" */

/* 播放器命令，imx6ull 上 aplay 由 alsa-utils 提供 */
#define AUDIO_PLAY_CMD          "aplay"

#endif
