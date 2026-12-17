#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

#include "em_hal_system.h"
#include "em_hal_brightness.h"
#include "base_utils.h"

#define SYSFS_PATH_MAX_LEN  128

static int brightness_default = 0;

/**
 * 读一个 sysfs 文本节点，去掉结尾换行
 */
static int sysfs_read_str(const char *path, char *buf, int len)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        return -1;
    }
    int n = (int)read(fd, buf, (size_t)(len - 1));
    close(fd);
    if (n <= 0) {
        return -1;
    }
    buf[n] = '\0';
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) {
        buf[--n] = '\0';
    }
    return n;
}

void em_hal_screen_resume(void)
{
    /* 息屏时亮度被置 0，亮屏时恢复 */
    em_hal_brightness_set_value(brightness_default > 0 ? brightness_default : 100);
}

void em_hal_screen_suspend(void)
{
    brightness_default = em_hal_brightness_get_value();
    if (brightness_default <= 0) {
        brightness_default = 100;
    }
    em_hal_brightness_set_value(0);
}

void em_hal_get_cpu_temp(char *buf, int len)
{
    char value[32] = {0};

    if (buf == NULL || len <= 0) {
        return;
    }
    buf[0] = '\0';

    /* i.MX6ULL 的 tempmon，单位 0.001 摄氏度 */
    if (sysfs_read_str("/sys/class/thermal/thermal_zone0/temp", value, sizeof(value)) > 0) {
        printf("temp : %s\n", value);
        snprintf(buf, len, "%s", value);
        return;
    }

    /* 老内核路径 */
    if (sysfs_read_str("/sys/devices/virtual/thermal/thermal_zone0/temp", value, sizeof(value)) > 0) {
        printf("temp : %s\n", value);
        snprintf(buf, len, "%s", value);
    }
}

void em_hal_get_cpu_clk(char *buf, int len)
{
    char value[32] = {0};

    if (buf == NULL || len <= 0) {
        return;
    }
    buf[0] = '\0';

    /* 当前频率，单位 kHz */
    if (sysfs_read_str("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq", value, sizeof(value)) > 0) {
        printf("cpu clk : %s kHz\n", value);
        snprintf(buf, len, "%s", value);
        return;
    }

    /* 没开 cpufreq 时用 /proc/cpuinfo 兜底 */
    int bytes = base_utils_shell_exec("grep -m1 'BogoMIPS' /proc/cpuinfo", buf, len);
    if (bytes > 0) {
        printf("cpuinfo : %s", buf);
    }
}

void em_hal_get_free_storage(char *buf, int len)
{
    int bytes;

    if (buf == NULL || len <= 0) {
        return;
    }

    bytes = base_utils_shell_exec("df -h /", buf, len);
    if (bytes > 0) {
        printf("free storage : %s", buf);
    }
}

void em_hal_reboot(void)
{
    printf("em_hal_reboot: reboot now\n");
    fflush(stdout);
    /* 同步一下再重启，避免资源文件没写进 flash */
    system("sync; reboot &");
}
