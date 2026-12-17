#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

#include "em_hal_audio.h"
#include "port_conf.h"

#define MAX_AUDIO_CMD_LEN       256
#define PLAYER_MAX_URL_LENGTH   256

/* 当前正在播放的 aplay 进程，-1 表示没有 */
static volatile pid_t aplay_pid = -1;

/* 输出通道（Headphone/Speaker）只在上电后初始化一次 */
static int audio_route_inited = 0;

static void audio_route_init(void)
{
    char cmd[MAX_AUDIO_CMD_LEN];

    if (audio_route_inited) {
        return;
    }
    audio_route_inited = 1;

    if (strlen(AUDIO_OUTPUT_CTRL) == 0) {
        return;
    }

    /* 打开输出通道并解除静音 */
    snprintf(cmd, sizeof(cmd), "amixer -c %s sset '%s' on >/dev/null 2>&1",
             AUDIO_MIXER_CARD, AUDIO_OUTPUT_CTRL);
    system(cmd);

    snprintf(cmd, sizeof(cmd), "amixer -c %s sset '%s' unmute >/dev/null 2>&1",
             AUDIO_MIXER_CARD, AUDIO_VOLUME_CTRL);
    system(cmd);
}

/**
 * 从 amixer 输出里取第一个百分比数值，例如
 *   Front Left: Playback 200 [78%] [-27.50dB] [on]
 * 解析结果就是 78
 */
static int parse_percent(const char *line)
{
    const char *p = strchr(line, '[');
    if (p == NULL) {
        return -1;
    }
    return atoi(p + 1);
}

int em_get_audio_vol(void)
{
    char command[MAX_AUDIO_CMD_LEN];
    char output[MAX_AUDIO_CMD_LEN];
    int volume = -1;

    audio_route_init();

    snprintf(command, sizeof(command), "amixer -c %s sget '%s'",
             AUDIO_MIXER_CARD, AUDIO_VOLUME_CTRL);

    FILE *fp = popen(command, "r");
    if (fp == NULL) {
        printf("em_get_audio_vol: popen failed\n");
        return 0;
    }

    while (fgets(output, sizeof(output), fp) != NULL) {
        /* 只解析带通道值的那几行 */
        if (strstr(output, "Playback:") == NULL &&
            strstr(output, "Mono:") == NULL) {
            continue;
        }
        int percent = parse_percent(output);
        if (percent >= 0) {
            volume = percent;
            break;
        }
    }
    pclose(fp);

    if (volume < 0) {
        printf("em_get_audio_vol: 控件 '%s' 读取失败，检查 port_conf.h 里的控件名\n",
               AUDIO_VOLUME_CTRL);
        volume = 0;
    }

    printf("em_get_audio_vol = %d\n", volume);
    return volume;
}

int em_set_audio_vol(int vol)
{
    char cmd[MAX_AUDIO_CMD_LEN];

    if (vol < 0) {
        vol = 0;
    }
    if (vol > 100) {
        vol = 100;
    }

    audio_route_init();

    memset(cmd, 0, sizeof(cmd));
    snprintf(cmd, sizeof(cmd), "amixer -c %s sset '%s' %d%%",
             AUDIO_MIXER_CARD, AUDIO_VOLUME_CTRL, vol);

    int ret = system(cmd);
    printf("em_set_audio_vol %s, ret %d\n", cmd, ret);
    return 0;
}

void em_stop_play_audio(void)
{
    if (aplay_pid > 0) {
        kill(aplay_pid, SIGKILL);
        waitpid(aplay_pid, NULL, 0);
        aplay_pid = -1;
    }

    /* 兜底：清掉可能残留的 aplay */
    system("killall -9 aplay 2>/dev/null");
}

int em_play_audio(const char *url)
{
    if (url == NULL) {
        return 0;
    }

    audio_route_init();

    /* 已经在播放就先停掉，避免两路声音叠加 */
    em_stop_play_audio();

    pid_t pid = fork();
    if (pid == 0) {
        /* 子进程：屏蔽 stdout 输出，避免污染串口日志 */
        freopen("/dev/null", "w", stdout);
        execlp(AUDIO_PLAY_CMD, AUDIO_PLAY_CMD, "-q", url, (char *)NULL);
        /* execlp 失败时退回到 system，兼容没装 aplay 命令别名的情况 */
        _exit(127);
    } else if (pid > 0) {
        aplay_pid = pid;
    } else {
        perror("em_play_audio: fork failed");
    }

    printf("em_play_audio %s\n", url);
    return 0;
}
