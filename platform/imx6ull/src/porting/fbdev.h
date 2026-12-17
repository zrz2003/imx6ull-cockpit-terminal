#ifndef _FBDEV_H_
#define _FBDEV_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>

#include "lvgl.h"

/**
 * 打开 /dev/fb0 并 mmap 到用户空间
 * @return 0 成功，-1 失败
 */
int fbdev_init(void);

/** 关闭帧缓冲 */
void fbdev_deinit(void);

/** 帧缓冲真实分辨率（以驱动上报为准，可能与 port_conf.h 里的配置不同） */
uint32_t fbdev_hor_res(void);
uint32_t fbdev_ver_res(void);

/** 每像素字节数（2=RGB565, 3=RGB888, 4=ARGB8888） */
uint32_t fbdev_bpp(void);

/** LVGL flush 回调：把绘制缓冲拷进 framebuffer */
void fbdev_flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p);

#ifdef __cplusplus
}
#endif

#endif
