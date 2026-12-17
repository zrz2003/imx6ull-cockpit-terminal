/* LED / car-light control. */
#define _POSIX_C_SOURCE 200809L

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "xz_device.h"
#include "xz_util.h"

static void led_disable_trigger(const char *path)
{
    char trig[256];
    const char *slash = strrchr(path, '/');
    size_t n;
    FILE *f;

    if (slash == NULL)
        return;
    n = (size_t)(slash - path);
    if (n + 9 >= sizeof(trig))
        return;

    memcpy(trig, path, n);
    snprintf(trig + n, sizeof(trig) - n, "/trigger");

    f = fopen(trig, "w");
    if (f != NULL) {
        fputs("none\n", f);
        fclose(f);
    }
}

static int write_led(const char *path, int on)
{
    FILE *f;

    led_disable_trigger(path);
    f = fopen(path, "w");
    if (f == NULL)
        return -1;

    fprintf(f, "%d\n", on ? 1 : 0);
    fclose(f);
    return 0;
}

static int dev_led_set(int idx, int on)
{
    int active_low = xz_env_bool("LED_ACTIVE_LOW", 1);
    unsigned char b[2];
    int fd;

    fd = open("/dev/100ask_led", O_WRONLY);
    if (fd < 0)
        return -1;

    b[0] = (unsigned char)idx;
    b[1] = (unsigned char)(active_low ? (on ? 0 : 1) : (on ? 1 : 0));

    if (write(fd, b, 2) != 2) {
        close(fd);
        return -1;
    }
    close(fd);
    return 0;
}

int xz_light_set(int idx, int on)
{
    static const char *cands[] = {
        "/sys/class/leds/user-led/brightness",
        "/sys/class/leds/sys-led/brightness",
        "/sys/class/leds/led1/brightness",
        "/sys/class/leds/led0/brightness",
        "/sys/class/leds/heartbeat/brightness",
        NULL
    };
    const char *env = xz_env_str("LIGHT_PATH", NULL);
    int i;

    if (dev_led_set(idx, on) == 0) {
        printf("[light] led%d %s\n", idx, on ? "on" : "off");
        return 0;
    }

    if (env != NULL) {
        if (write_led(env, on) == 0) {
            printf("[light] led%d %s\n", idx, on ? "on" : "off");
            return 0;
        }
        return -1;
    }

    for (i = 0; cands[i] != NULL; i++) {
        if (write_led(cands[i], on) == 0) {
            printf("[light] led%d %s\n", idx, on ? "on" : "off");
            return 0;
        }
    }

    fprintf(stderr, "[light] no controllable LED\n");
    return -1;
}
