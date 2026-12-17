/**
 * @file lv_port_disp.c
 * @brief LVGL 显示接口（i.MX6ULL framebuffer）
 */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "lv_port_disp.h"
#include "lvgl.h"
#include "port_conf.h"
#include "fbdev.h"

/* 绘制缓冲按屏幕的 1/DRAW_BUF_DIV 高度分配，两块交替使用（双缓冲）
 * 1024x600x32bpp 时每块 1024*60*4 ≈ 240KB，两块约 480KB */
#define DRAW_BUF_DIV    5

static lv_color_t *draw_buf_1;
static lv_color_t *draw_buf_2;

void lv_port_disp_init(bool is_disp_orientation)
{
    (void)is_disp_orientation;      /* imx6ull 屏幕方向由硬件/驱动决定，不做旋转 */

    /*-------------------------
     * 打开 framebuffer
     * -----------------------*/
    if (fbdev_init() != 0) {
        LV_LOG_ERROR("fbdev_init error");
        return;
    }

    /* 分辨率以 framebuffer 驱动上报的为准，和 port_conf.h 里的配置不一致时会打印出来 */
    uint32_t width  = fbdev_hor_res();
    uint32_t height = fbdev_ver_res();

    if (width != DISP_HOR_RES || height != DISP_VER_RES) {
        printf("fbdev: 屏幕实际分辨率 %ux%u 与 port_conf.h 配置 %dx%d 不一致，"
               "以 framebuffer 为准\n",
               width, height, DISP_HOR_RES, DISP_VER_RES);
    }

    /*-----------------------------
     * 创建绘制缓冲
     *----------------------------*/
    uint32_t buf_px = width * (height / DRAW_BUF_DIV);
    if (buf_px < width) {           /* 极端小屏兜底 */
        buf_px = width;
    }

    draw_buf_1 = (lv_color_t *)malloc((size_t)buf_px * sizeof(lv_color_t));
    draw_buf_2 = (lv_color_t *)malloc((size_t)buf_px * sizeof(lv_color_t));
    if (draw_buf_1 == NULL || draw_buf_2 == NULL) {
        LV_LOG_ERROR("draw buffer malloc error");
        free(draw_buf_1);
        free(draw_buf_2);
        draw_buf_1 = NULL;
        draw_buf_2 = NULL;
        fbdev_deinit();
        return;
    }

    static lv_disp_draw_buf_t draw_buf_dsc;
    lv_disp_draw_buf_init(&draw_buf_dsc, draw_buf_1, draw_buf_2, buf_px);

    /*-----------------------------------
     * 向 LVGL 注册显示设备
     *----------------------------------*/
    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.draw_buf    = &draw_buf_dsc;
    disp_drv.flush_cb    = fbdev_flush;
    disp_drv.hor_res     = (lv_coord_t)width;
    disp_drv.ver_res     = (lv_coord_t)height;
    disp_drv.antialiasing = 1;

    lv_disp_drv_register(&disp_drv);
}

void lv_port_disp_deinit(void)
{
    free(draw_buf_1);
    free(draw_buf_2);
    draw_buf_1 = NULL;
    draw_buf_2 = NULL;
    fbdev_deinit();
}
