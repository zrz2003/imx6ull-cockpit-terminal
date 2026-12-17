/**
 * @file lv_port_indev.c
 * @brief LVGL 输入接口（i.MX6ULL evdev 触摸屏）
 *
 * 说明：
 *  - 支持单点触摸的 ABS_X/ABS_Y 和 ABS_MT_POSITION_X/ABS_MT_POSITION_Y；
 *  - 触摸芯片上报范围（比如 0~4095）和屏幕分辨率（0~1023/0~599）不一致时，
 *    会自动按 EVIOCGABS 拿到的范围线性缩放，见 port_conf.h 的 INDEV_SCALE_TO_SCREEN；
 *  - 方向不对时用 INDEV_SWAP_XY / INDEV_MIRROR_X / INDEV_MIRROR_Y 修正。
 */

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/ioctl.h>
#include <linux/input.h>

#include "lv_port_indev.h"
#include "lvgl.h"
#include "port_conf.h"
#include "fbdev.h"

static int evdev_fd = -1;
static lv_indev_t *indev;

static lv_coord_t s_disp_w = DISP_HOR_RES;
static lv_coord_t s_disp_h = DISP_VER_RES;

static int32_t s_raw_x;
static int32_t s_raw_y;
static lv_indev_state_t s_state = LV_INDEV_STATE_REL;

static struct input_absinfo s_abs_x;
static struct input_absinfo s_abs_y;
static bool s_abs_x_ok;
static bool s_abs_y_ok;

static bool get_abs_range(unsigned long code, struct input_absinfo *info)
{
    if (ioctl(evdev_fd, EVIOCGABS(code), info) != 0) {
        return false;
    }
    /* 范围无效时认为不需要缩放 */
    if (info->maximum <= info->minimum) {
        return false;
    }
    printf("evdev: abs 0x%lx range [%d ~ %d], fuzz=%d flat=%d\n",
           code, info->minimum, info->maximum, info->fuzz, info->flat);
    return true;
}

/**
 * 把触摸上报值映射成屏幕坐标
 */
static lv_coord_t map_value(int32_t value, const struct input_absinfo *ai,
                            bool abs_ok, lv_coord_t max_out)
{
    int32_t out = value;

    if (INDEV_SCALE_TO_SCREEN && abs_ok) {
        int64_t range = (int64_t)ai->maximum - (int64_t)ai->minimum;
        if (range > 0) {
            /* 四舍五入到最近的像素 */
            out = (int32_t)((((int64_t)(value - ai->minimum) * max_out) + range / 2) / range);
        }
    }

    if (out < 0) {
        out = 0;
    }
    if (out > max_out) {
        out = max_out;
    }
    return (lv_coord_t)out;
}

int evdev_init(void)
{
    evdev_fd = open(EVDEV_PATH, O_RDWR | O_NOCTTY | O_NDELAY);
    if (evdev_fd < 0) {
        perror("unable to open evdev interface: " EVDEV_PATH);
        return -1;
    }

    fcntl(evdev_fd, F_SETFL, O_ASYNC | O_NONBLOCK);

    /* 屏幕分辨率以 framebuffer 为准，触摸坐标按它缩放 */
    if (fbdev_hor_res() > 0 && fbdev_ver_res() > 0) {
        s_disp_w = (lv_coord_t)fbdev_hor_res();
        s_disp_h = (lv_coord_t)fbdev_ver_res();
    }

    s_abs_x_ok = get_abs_range(ABS_X, &s_abs_x);
    s_abs_y_ok = get_abs_range(ABS_Y, &s_abs_y);
    if (!s_abs_x_ok) {
        s_abs_x_ok = get_abs_range(ABS_MT_POSITION_X, &s_abs_x);
    }
    if (!s_abs_y_ok) {
        s_abs_y_ok = get_abs_range(ABS_MT_POSITION_Y, &s_abs_y);
    }

    s_raw_x = 0;
    s_raw_y = 0;
    s_state = LV_INDEV_STATE_REL;
    return 0;
}

/**
 * 读取触摸事件，交给 LVGL
 */
static void evdev_read(lv_indev_drv_t *drv, lv_indev_data_t *data)
{
    (void)drv;

    if (evdev_fd < 0) {
        data->state = LV_INDEV_STATE_REL;
        return;
    }

    struct input_event in;
    while (read(evdev_fd, &in, sizeof(in)) == (ssize_t)sizeof(in)) {
        switch (in.type) {
            case EV_ABS:
                if (in.code == ABS_X || in.code == ABS_MT_POSITION_X) {
                    s_raw_x = in.value;
                } else if (in.code == ABS_Y || in.code == ABS_MT_POSITION_Y) {
                    s_raw_y = in.value;
                } else if (in.code == ABS_MT_TRACKING_ID) {
                    /* 多点协议 B：Tracking ID 为 -1 表示最后一个触点抬起 */
                    if (in.value == -1) {
                        s_state = LV_INDEV_STATE_REL;
                    }
                }
                break;

            case EV_KEY:
                if (in.code == BTN_TOUCH || in.code == BTN_LEFT) {
                    s_state = (in.value == 0) ? LV_INDEV_STATE_REL : LV_INDEV_STATE_PR;
                }
                break;

            default:
                break;
        }
    }

    int32_t raw_x = s_raw_x;
    int32_t raw_y = s_raw_y;
    const struct input_absinfo *ai_x = &s_abs_x;
    const struct input_absinfo *ai_y = &s_abs_y;
    bool ok_x = s_abs_x_ok;
    bool ok_y = s_abs_y_ok;
    lv_coord_t max_x = s_disp_w - 1;
    lv_coord_t max_y = s_disp_h - 1;

#if INDEV_SWAP_XY
    raw_x = s_raw_y;
    raw_y = s_raw_x;
    ai_x  = &s_abs_y;
    ai_y  = &s_abs_x;
    ok_x  = s_abs_y_ok;
    ok_y  = s_abs_x_ok;
#endif

    lv_coord_t x = map_value(raw_x, ai_x, ok_x, max_x);
    lv_coord_t y = map_value(raw_y, ai_y, ok_y, max_y);

#if INDEV_MIRROR_X
    x = max_x - x;
#endif
#if INDEV_MIRROR_Y
    y = max_y - y;
#endif

    data->point.x = x;
    data->point.y = y;
    data->state   = s_state;

    /* 调试触摸坐标时放开下面这行，会刷屏 */
    /* printf("indev x,y=%d,%d state=%d\n", x, y, s_state); */
}

void lv_port_indev_init(void)
{
    static lv_indev_drv_t indev_drv;

    /* 初始化触摸屏 */
    if (evdev_init() != 0) {
        printf("indev: touch device " EVDEV_PATH " open failed, "
               "check port_conf.h EVDEV_PATH\n");
    }

    /* 注册输入设备 */
    lv_indev_drv_init(&indev_drv);
    indev_drv.type    = LV_INDEV_TYPE_POINTER;
    indev_drv.read_cb = evdev_read;
    indev_drv.scroll_limit = 30;
    indev_drv.scroll_throw = 8;
    indev = lv_indev_drv_register(&indev_drv);
}

void lv_port_indev_deinit(void)
{
    if (indev != NULL) {
        lv_indev_delete(indev);
        indev = NULL;
    }
    if (evdev_fd >= 0) {
        close(evdev_fd);
        evdev_fd = -1;
    }
}
