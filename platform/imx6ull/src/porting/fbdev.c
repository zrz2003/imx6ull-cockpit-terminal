/**
 * @file fbdev.c
 * @brief i.MX6ULL framebuffer (/dev/fb0) 显示驱动
 *
 * 说明：
 *  - 不依赖 GPU/PXP，纯 CPU 渲染 + memcpy 到 framebuffer；
 *  - 支持 32bpp(ARGB8888/XRGB8888)、16bpp(RGB565)、24bpp(RGB888) 三种屏幕；
 *  - 通过 finfo.line_length 计算行跨度，兼容 xres_virtual > xres 的情况。
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/fb.h>

#include "fbdev.h"
#include "port_conf.h"

typedef struct {
    int fd;
    uint8_t *mem;                       /* mmap 后的显存首地址 */
    size_t mem_len;                     /* smem_len */
    struct fb_var_screeninfo vinfo;
    struct fb_fix_screeninfo finfo;
    uint32_t hor_res;
    uint32_t ver_res;
    uint32_t bpp;                       /* bytes per pixel */
} fbdev_t;

static fbdev_t s_fb = { .fd = -1 };

int fbdev_init(void)
{
    if (s_fb.fd >= 0) {
        return 0;
    }

    s_fb.fd = open(FBDEV_PATH, O_RDWR);
    if (s_fb.fd < 0) {
        perror("fbdev: open " FBDEV_PATH);
        return -1;
    }

    if (ioctl(s_fb.fd, FBIOGET_VSCREENINFO, &s_fb.vinfo) < 0) {
        perror("fbdev: FBIOGET_VSCREENINFO");
        close(s_fb.fd);
        s_fb.fd = -1;
        return -1;
    }

    if (ioctl(s_fb.fd, FBIOGET_FSCREENINFO, &s_fb.finfo) < 0) {
        perror("fbdev: FBIOGET_FSCREENINFO");
        close(s_fb.fd);
        s_fb.fd = -1;
        return -1;
    }

    s_fb.hor_res = s_fb.vinfo.xres;
    s_fb.ver_res = s_fb.vinfo.yres;
    s_fb.bpp     = s_fb.vinfo.bits_per_pixel / 8;
    s_fb.mem_len = s_fb.finfo.smem_len;

    if (s_fb.bpp != 2 && s_fb.bpp != 3 && s_fb.bpp != 4) {
        fprintf(stderr, "fbdev: unsupported bpp = %u\n", s_fb.vinfo.bits_per_pixel);
        close(s_fb.fd);
        s_fb.fd = -1;
        return -1;
    }

    s_fb.mem = (uint8_t *)mmap(NULL, s_fb.mem_len,
                               PROT_READ | PROT_WRITE,
                               MAP_SHARED, s_fb.fd, 0);
    if (s_fb.mem == MAP_FAILED) {
        perror("fbdev: mmap");
        s_fb.mem = NULL;
        close(s_fb.fd);
        s_fb.fd = -1;
        return -1;
    }

    printf("fbdev: %s %ux%u %ubpp, line_length=%u, smem_len=%u\n",
           FBDEV_PATH, s_fb.hor_res, s_fb.ver_res,
           s_fb.vinfo.bits_per_pixel, s_fb.finfo.line_length,
           (unsigned)s_fb.mem_len);

    return 0;
}

void fbdev_deinit(void)
{
    if (s_fb.mem != NULL) {
        munmap(s_fb.mem, s_fb.mem_len);
        s_fb.mem = NULL;
    }
    if (s_fb.fd >= 0) {
        close(s_fb.fd);
        s_fb.fd = -1;
    }
}

uint32_t fbdev_hor_res(void)
{
    return s_fb.hor_res;
}

uint32_t fbdev_ver_res(void)
{
    return s_fb.ver_res;
}

uint32_t fbdev_bpp(void)
{
    return s_fb.bpp;
}

void fbdev_flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p)
{
    int32_t x1 = area->x1;
    int32_t y1 = area->y1;
    int32_t x2 = area->x2;
    int32_t y2 = area->y2;

    /* 越界直接返回 */
    if (s_fb.mem == NULL || x2 < 0 || y2 < 0 ||
        x1 >= (int32_t)s_fb.hor_res || y1 >= (int32_t)s_fb.ver_res) {
        lv_disp_flush_ready(drv);
        return;
    }

    /* 裁剪到屏幕范围内 */
    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x2 >= (int32_t)s_fb.hor_res) x2 = (int32_t)s_fb.hor_res - 1;
    if (y2 >= (int32_t)s_fb.ver_res) y2 = (int32_t)s_fb.ver_res - 1;

    const uint32_t w         = (uint32_t)(x2 - x1 + 1);
    const uint32_t line_size = s_fb.finfo.line_length;

    for (int32_t y = y1; y <= y2; y++) {
        uint8_t *dst = s_fb.mem + (size_t)y * line_size + (size_t)x1 * s_fb.bpp;

        switch (s_fb.bpp) {
            case 4:
                memcpy(dst, color_p, (size_t)w * 4);
                break;
            case 3: {
                uint8_t *d = dst;
                for (uint32_t i = 0; i < w; i++) {
                    uint32_t c = lv_color_to32(color_p[i]);
                    d[0] = (uint8_t)((c >> 0) & 0xFF);   /* B */
                    d[1] = (uint8_t)((c >> 8) & 0xFF);   /* G */
                    d[2] = (uint8_t)((c >> 16) & 0xFF);  /* R */
                    d += 3;
                }
                break;
            }
            case 2: {
                uint16_t *d = (uint16_t *)dst;
                for (uint32_t i = 0; i < w; i++) {
                    d[i] = lv_color_to16(color_p[i]);
                }
                break;
            }
            default:
                break;
        }

        color_p += w;
    }

    /* 必须调用，告诉 LVGL 这块区域刷完了 */
    lv_disp_flush_ready(drv);
}
