#ifndef LV_PORT_DISP_H
#define LV_PORT_DISP_H

#ifdef __cplusplus
extern "C" {
#endif
#include <stdbool.h>

/**
 * @brief 显示驱动初始化（framebuffer）
 * @param is_disp_orientation 是否使用默认屏幕方向（imx6ull 没有硬件旋转，
 *                            参数保留是为了接口统一）
 */
void lv_port_disp_init(bool is_disp_orientation);
void lv_port_disp_deinit(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
