#ifndef _WPA_CONF_H_
#define _WPA_CONF_H_

/* ==========================================================================
 * wpa_supplicant 相关路径配置
 *
 * 不同板卡的目录布局不一样：
 *   - imx6ull：/etc/wpa_supplicant.conf + /var/run/wpa_supplicant/
 *              （imx6ull.cmake 里定义了 IMX6ULL_PLATFORM）
 *
 * 想改成本板实际路径，直接改下面的默认值，或者编译时用
 *   -DWPA_CTRL_SOCKET_DIR=\"/your/path\"
 * 覆盖（都有 #ifndef 保护）。
 * ========================================================================== */

#ifdef IMX6ULL_PLATFORM

/* 无线网卡名 */
#ifndef WPA_STA_IFNAME
#define WPA_STA_IFNAME          "wlan0"
#endif

/* wpa_supplicant 配置文件路径（buildroot 默认位置） */
#ifndef WPA_STA_CONFIG_PATH
#define WPA_STA_CONFIG_PATH     "/etc/wpa_supplicant.conf"
#endif

/* 控制接口 socket 目录，wpa_supplicant -B 启动后生成 <目录>/<网卡名> */
#ifndef WPA_CTRL_SOCKET_DIR
#define WPA_CTRL_SOCKET_DIR     "/var/run/wpa_supplicant"
#endif

#else   /* 其它平台默认 */

#ifndef WPA_STA_IFNAME
#define WPA_STA_IFNAME          "wlan0"
#endif

#ifndef WPA_STA_CONFIG_PATH
#define WPA_STA_CONFIG_PATH     "/etc/wifi/wpa_supplicant/wpa_supplicant.conf"
#endif

#ifndef WPA_CTRL_SOCKET_DIR
#define WPA_CTRL_SOCKET_DIR     "/etc/wifi/wpa_supplicant/sockets"
#endif

#endif  /* IMX6ULL_PLATFORM */

#endif
