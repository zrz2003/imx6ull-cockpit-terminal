/**
 * @file wpa_ctrl_client.c
 * @brief wpa_supplicant 控制接口的本地实现（替代板子上的 libwpa_client.so）
 *
 * 背景：
 *   有些板端文件系统自带 libwpa_client.so，wifi 组件直接链接即可。
 *   有些平台（如 i.MX6ULL 的 buildroot 文件系统）没有这个库，只有
 *   wpa_supplicant 可执行程序。此时用本文件里基于 unix socket 的实现，
 *   接口与 wpa_ctrl.h 保持一致，wifi 组件代码不用改。
 *
 * 实现参照 wpa_supplicant/src/common/wpa_ctrl.c 的控制接口协议：
 *   - 客户端创建 unix socket（优先 SOCK_DGRAM，失败退回 SOCK_STREAM）；
 *   - 连到 wpa_supplicant 的 ctrl socket；
 *   - 命令以 '\n' 结尾发送，回复以空行结束；
 *   - 以 '<' 或 '> ' 开头的消息是 wpa_supplicant 主动上报的事件，需要跳过。
 *
 * 编译开关：CMake 里 SDK_HAS_WPA_CLIENT=OFF 时才会编进来
 * （见 component/wifi/CMakeLists.txt）。
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/select.h>
#include <sys/types.h>

#include "common/wpa_ctrl.h"

#define CTRL_REPLY_SIZE     4096
#define CTRL_REQUEST_TIMEOUT_S  10

struct wpa_ctrl {
    int s;
    struct sockaddr_un local;
    struct sockaddr_un dest;
};

static int ctrl_set_nonblock(int s)
{
    int flags = fcntl(s, F_GETFL, 0);
    if (flags < 0) {
        return -1;
    }
    return fcntl(s, F_SETFL, flags | O_NONBLOCK);
}

/**
 * 尝试用指定 socket 类型连接 wpa_supplicant
 */
static int ctrl_connect(int type, const char *ctrl_path, const char *cli_path,
                        struct wpa_ctrl *ctrl)
{
    int s = socket(AF_UNIX, type, 0);
    if (s < 0) {
        return -1;
    }

    memset(&ctrl->local, 0, sizeof(ctrl->local));
    ctrl->local.sun_family = AF_UNIX;
    if (cli_path != NULL && cli_path[0] == '/') {
        snprintf(ctrl->local.sun_path, sizeof(ctrl->local.sun_path),
                 "%s_%d", cli_path, (int)getpid());
    } else {
        snprintf(ctrl->local.sun_path, sizeof(ctrl->local.sun_path),
                 "/tmp/wpa_ctrl_%d", (int)getpid());
    }
    unlink(ctrl->local.sun_path);

    if (bind(s, (struct sockaddr *)&ctrl->local, sizeof(ctrl->local)) < 0) {
        close(s);
        return -1;
    }

    memset(&ctrl->dest, 0, sizeof(ctrl->dest));
    ctrl->dest.sun_family = AF_UNIX;
    strncpy(ctrl->dest.sun_path, ctrl_path, sizeof(ctrl->dest.sun_path) - 1);

    if (connect(s, (struct sockaddr *)&ctrl->dest, sizeof(ctrl->dest)) < 0) {
        close(s);
        unlink(ctrl->local.sun_path);
        return -1;
    }

    ctrl_set_nonblock(s);
    ctrl->s = s;
    return 0;
}

struct wpa_ctrl *wpa_ctrl_open2(const char *ctrl_path, const char *cli_path)
{
    struct wpa_ctrl *ctrl;

    if (ctrl_path == NULL) {
        return NULL;
    }

    ctrl = (struct wpa_ctrl *)calloc(1, sizeof(*ctrl));
    if (ctrl == NULL) {
        return NULL;
    }
    ctrl->s = -1;

    /* 先试 DGRAM（wpa_supplicant 默认），再试 STREAM */
    if (ctrl_connect(SOCK_DGRAM, ctrl_path, cli_path, ctrl) != 0 &&
        ctrl_connect(SOCK_STREAM, ctrl_path, cli_path, ctrl) != 0) {
        printf("wpa_ctrl: connect to %s failed (%s)\n", ctrl_path, strerror(errno));
        free(ctrl);
        return NULL;
    }

    return ctrl;
}

struct wpa_ctrl *wpa_ctrl_open(const char *ctrl_path)
{
    return wpa_ctrl_open2(ctrl_path, NULL);
}

void wpa_ctrl_close(struct wpa_ctrl *ctrl)
{
    if (ctrl == NULL) {
        return;
    }
    if (ctrl->s >= 0) {
        close(ctrl->s);
    }
    if (ctrl->local.sun_path[0] != '\0') {
        unlink(ctrl->local.sun_path);
    }
    free(ctrl);
}

int wpa_ctrl_request(struct wpa_ctrl *ctrl, const char *cmd, size_t cmd_len,
                     char *reply, size_t *reply_len,
                     void (*msg_cb)(char *msg, size_t len))
{
    struct timeval tv;
    fd_set rfds;
    int res;
    const char *_cmd = cmd;
    size_t _cmd_len = cmd_len;
    char *cmd_buf = NULL;

    if (ctrl == NULL || ctrl->s < 0 || reply == NULL || reply_len == NULL) {
        return -1;
    }

    /* 命令必须以 '\n' 结尾 */
    if (cmd_len == 0 || cmd[cmd_len - 1] != '\n') {
        cmd_buf = (char *)malloc(cmd_len + 1);
        if (cmd_buf == NULL) {
            return -1;
        }
        memcpy(cmd_buf, cmd, cmd_len);
        cmd_buf[cmd_len] = '\n';
        _cmd = cmd_buf;
        _cmd_len = cmd_len + 1;
    }

    res = (int)send(ctrl->s, _cmd, _cmd_len, 0);
    free(cmd_buf);
    if (res < 0) {
        return -2;
    }

    for (;;) {
        tv.tv_sec  = CTRL_REQUEST_TIMEOUT_S;
        tv.tv_usec = 0;
        FD_ZERO(&rfds);
        FD_SET(ctrl->s, &rfds);

        res = select(ctrl->s + 1, &rfds, NULL, NULL, &tv);
        if (res < 0) {
            return res;
        }
        if (res == 0) {
            /* 超时，没有回复 */
            return 0;
        }

        res = (int)recv(ctrl->s, reply, *reply_len, 0);
        if (res < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;
            }
            return res;
        }

        /* 以 '<' 或 '> ' 开头的是主动上报事件，不是当前命令的应答 */
        if ((res > 0 && reply[0] == '<') ||
            (res > 6 && reply[0] == '>' && reply[1] == ' ')) {
            if (msg_cb != NULL) {
                msg_cb(reply + 1, (size_t)res - 1);
            }
            continue;
        }

        *reply_len = (size_t)res;
        break;
    }

    return 0;
}

int wpa_ctrl_attach(struct wpa_ctrl *ctrl)
{
    char buf[CTRL_REPLY_SIZE];
    size_t len = sizeof(buf);
    int ret;

    if (ctrl == NULL || ctrl->s < 0) {
        return -1;
    }

    ret = wpa_ctrl_request(ctrl, "ATTACH", 6, buf, &len, NULL);
    if (ret == 0 && len >= 3 && memcmp(buf, "OK\n", 3) == 0) {
        return 0;
    }
    return -2;
}

int wpa_ctrl_detach(struct wpa_ctrl *ctrl)
{
    char buf[CTRL_REPLY_SIZE];
    size_t len = sizeof(buf);
    int ret;

    if (ctrl == NULL || ctrl->s < 0) {
        return -1;
    }

    ret = wpa_ctrl_request(ctrl, "DETACH", 6, buf, &len, NULL);
    if (ret == 0 && len >= 3 && memcmp(buf, "OK\n", 3) == 0) {
        return 0;
    }
    return -2;
}

int wpa_ctrl_recv(struct wpa_ctrl *ctrl, char *reply, size_t *reply_len)
{
    int res;

    if (ctrl == NULL || ctrl->s < 0 || reply == NULL || reply_len == NULL) {
        return -1;
    }

    res = (int)recv(ctrl->s, reply, *reply_len, 0);
    if (res < 0) {
        return res;
    }
    *reply_len = (size_t)res;
    return 0;
}

int wpa_ctrl_pending(struct wpa_ctrl *ctrl)
{
    char buf;
    int res;

    if (ctrl == NULL || ctrl->s < 0) {
        return -1;
    }

    res = (int)recv(ctrl->s, &buf, 1, MSG_PEEK);
    if (res < 0) {
        /* EAGAIN 表示暂时没有事件 */
        return 0;
    }
    return res > 0 ? 1 : 0;
}

int wpa_ctrl_get_fd(struct wpa_ctrl *ctrl)
{
    if (ctrl == NULL) {
        return -1;
    }
    return ctrl->s;
}

void wpa_ctrl_cleanup(void)
{
    /* 本地实现不需要额外的全局资源 */
}
