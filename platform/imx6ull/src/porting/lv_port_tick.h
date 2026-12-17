#ifndef LV_PORT_TICK_H
#define LV_PORT_TICK_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* 给 LVGL 提供毫秒级时基（lv_conf.h 里 LV_TICK_CUSTOM 引用了它） */
uint32_t lvgl_port_tick(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
