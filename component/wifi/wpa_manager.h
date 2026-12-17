#ifndef _WPA_MANAGER_H_
#define _WPA_MANAGER_H_

#include "wpa_conf.h"

/* 网卡名 / wpa_supplicant 配置文件路径，实际取值见 wpa_conf.h（可按平台覆盖） */
#define STA_IFNAME  WPA_STA_IFNAME
#define STA_CONFIG_PATH WPA_STA_CONFIG_PATH

typedef enum{
    WPA_WIFI_INACTIVE = 0, //未启动
    WPA_WIFI_SCANNING,     //扫描中
    WPA_WIFI_DISCONNECT,   //未连接
    WPA_WIFI_CONNECT,      //连接成功
    WPA_WIFI_WRONG_KEY,    //密码错误
}WPA_WIFI_CONNECT_STATUS_E;

typedef enum{
    WPA_WIFI_CLOSE = 0,
    WPA_WIFI_OPEN,
}WPA_WIFI_STATUS_E;

typedef struct 
{
    char ssid[32];
    char psw[32];
}wpa_ctrl_wifi_info_t;

typedef void (* connect_status_callback_fun)(WPA_WIFI_CONNECT_STATUS_E status);
typedef void (* wifi_status_callback_fun)(WPA_WIFI_STATUS_E status);

int wpa_manager_open(void);

void wpa_manager_wifi_status(void);

int wpa_manager_wifi_connect(wpa_ctrl_wifi_info_t *wifi_info);

void wpa_manager_add_callback(wifi_status_callback_fun wifi_status_f,
                                connect_status_callback_fun connect_status_f);

#endif