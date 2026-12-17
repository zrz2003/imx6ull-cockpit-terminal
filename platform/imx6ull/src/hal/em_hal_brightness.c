#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>

#include "em_hal_brightness.h"
#include "port_conf.h"

#define SYSFS_PATH_MAX_LEN  128

/**
 * 查找背光节点目录：
 *   1. /sys/class/backlight/<BACKLIGHT_NAME>
 *   2. /sys/class/backlight 下第一个可用节点
 *   3. 兼容用 LED 做背光的板子：/sys/class/leds/<BACKLIGHT_NAME>
 * @return 0 成功，-1 失败
 */
static int backlight_dir(char *out, int len)
{
    static char cached[SYSFS_PATH_MAX_LEN] = {0};

    if (cached[0] != '\0') {
        snprintf(out, len, "%s", cached);
        return 0;
    }

    snprintf(cached, sizeof(cached), "/sys/class/backlight/%s", BACKLIGHT_NAME);
    if (access(cached, F_OK) != 0) {
        DIR *dir = opendir("/sys/class/backlight");
        struct dirent *ent;
        int found = 0;
        if (dir != NULL) {
            while ((ent = readdir(dir)) != NULL) {
                if (ent->d_name[0] == '.') {
                    continue;
                }
                snprintf(cached, sizeof(cached), "/sys/class/backlight/%s", ent->d_name);
                found = 1;
                break;
            }
            closedir(dir);
        }
        if (!found) {
            /* 最后再试一次 LED 背光 */
            snprintf(cached, sizeof(cached), "/sys/class/leds/%s", BACKLIGHT_NAME);
            if (access(cached, F_OK) != 0) {
                return -1;
            }
        }
    }

    snprintf(out, len, "%s", cached);
    printf("em_hal_brightness: use %s\n", cached);
    return 0;
}

static int sysfs_read_int(const char *path, int *value)
{
    char buf[32] = {0};
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        return -1;
    }
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) {
        return -1;
    }
    *value = atoi(buf);
    return 0;
}

static int sysfs_write_int(const char *path, int value)
{
    char buf[32];
    int len = snprintf(buf, sizeof(buf), "%d", value);
    int fd = open(path, O_WRONLY);
    if (fd < 0) {
        return -1;
    }
    ssize_t n = write(fd, buf, (size_t)len);
    close(fd);
    return (n == len) ? 0 : -1;
}

/**
 * 设置亮度，入参 0~100，内部按 max_brightness 换算
 */
void em_hal_brightness_set_value(int value)
{
    char dir[SYSFS_PATH_MAX_LEN];
    char path[SYSFS_PATH_MAX_LEN];
    int max_brightness = 0;

    if (value < 0) {
        value = 0;
    }
    if (value > 100) {
        value = 100;
    }

    if (backlight_dir(dir, sizeof(dir)) != 0) {
        printf("em_hal_brightness: 找不到背光节点，请检查 port_conf.h BACKLIGHT_NAME\n");
        return;
    }

    snprintf(path, sizeof(path), "%s/max_brightness", dir);
    if (sysfs_read_int(path, &max_brightness) != 0 || max_brightness <= 0) {
        max_brightness = 100;    /* 没有 max_brightness 就按 0~100 处理 */
    }

    int brightness = max_brightness * value / 100;

    snprintf(path, sizeof(path), "%s/brightness", dir);
    if (sysfs_write_int(path, brightness) != 0) {
        /* 部分平台需要 root 权限 */
        printf("em_hal_brightness: 写 %s = %d 失败（权限？）\n", path, brightness);
        return;
    }

    printf("em_hal_brightness_set_value = %d (%d/%d)\n",
           value, brightness, max_brightness);
}

/**
 * 读取当前亮度，返回 0~100
 */
int em_hal_brightness_get_value(void)
{
    char dir[SYSFS_PATH_MAX_LEN];
    char path[SYSFS_PATH_MAX_LEN];
    int max_brightness = 0;
    int brightness = 0;

    if (backlight_dir(dir, sizeof(dir)) != 0) {
        return 0;
    }

    snprintf(path, sizeof(path), "%s/max_brightness", dir);
    if (sysfs_read_int(path, &max_brightness) != 0 || max_brightness <= 0) {
        max_brightness = 100;
    }

    snprintf(path, sizeof(path), "%s/brightness", dir);
    if (sysfs_read_int(path, &brightness) != 0) {
        return 0;
    }

    int value = brightness * 100 / max_brightness;
    printf("em_hal_brightness_get_value = %d (%d/%d)\n",
           value, brightness, max_brightness);
    return value;
}
