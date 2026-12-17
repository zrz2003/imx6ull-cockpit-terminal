/* Xiaozhi WebSocket session and protocol handling. */
#define _POSIX_C_SOURCE 200809L

#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "xz_config.h"
#include "xz_device.h"
#include "xz_json.h"
#include "xz_mcp.h"
#include "xz_protocol.h"
#include "xz_util.h"
#include "xz_voice.h"
#include "xz_ws.h"

static pthread_mutex_t g_ws_lock = PTHREAD_MUTEX_INITIALIZER;
static xz_ws_t *volatile g_ws;
static volatile int g_running;
static volatile int g_stop_requested;
static volatile int g_listening;
static volatile int g_tts_active;
static volatile int g_hello_done;
static char g_session[128];
static int g_verbose;
static int g_tx_port;
static int g_rx_port;
static int g_ctl_port;
static int g_udp_out = -1;
static pthread_t g_audio_tid;
static pthread_t g_ctl_tid;
static int g_audio_started;
static int g_ctl_started;

static void start_listen(void)
{
    char msg[256];

    snprintf(msg, sizeof(msg),
             "{\"session_id\":\"%s\",\"type\":\"listen\","
             "\"state\":\"start\",\"mode\":\"auto\"}", g_session);
    g_listening = 1;

    if (xz_ws_send_text(g_ws, msg) == 0)
        printf("[xz] listen start (session=%s)\n",
               g_session[0] ? g_session : "empty");
    else
        fprintf(stderr, "[xz] listen start send failed\n");
}

static void process_hello(const char *json)
{
    char session[128] = "";

    if (xz_json_get_string(json, "session_id", session, sizeof(session)) == 0) {
        snprintf(g_session, sizeof(g_session), "%s", session);
        printf("[xz] hello session=%s\n", g_session);
    } else {
        g_session[0] = '\0';
        printf("[xz] hello without session_id\n");
    }

    g_hello_done = 1;
    xz_voice_emit(XZ_EV_READY, g_session[0] ? g_session : NULL);
}

static void process_tts(const char *json)
{
    char state[32] = "";
    char text[512] = "";

    xz_json_get_string(json, "text", text, sizeof(text));

    if (xz_json_get_string(json, "state", state, sizeof(state)) != 0) {
        if (text[0] != '\0')
            xz_voice_emit(XZ_EV_REPLY_TEXT, text);
        return;
    }

    if (strcmp(state, "stop") == 0) {
        g_tts_active = 0;
        xz_voice_emit(XZ_EV_READY, NULL);
        start_listen();
    } else if (strcmp(state, "start") == 0) {
        g_tts_active = 1;
        g_listening = 0;
        xz_voice_emit(XZ_EV_SPEAKING, NULL);
    } else {
        xz_voice_emit(XZ_EV_SPEAKING, NULL);
        if (text[0] != '\0')
            xz_voice_emit(XZ_EV_REPLY_TEXT, text);
    }

    if (g_verbose)
        printf("[xz] tts %s\n", state);
}

static void process_stt(const char *json)
{
    char text[256] = "";
    int led = 0;

    if (xz_json_get_string(json, "text", text, sizeof(text)) != 0)
        return;

    printf("[xz] stt: %s\n", text);
    xz_voice_emit(XZ_EV_USER_TEXT, text);
    xz_voice_emit(XZ_EV_THINKING, NULL);

    if (strstr(text, "灯1") != NULL || strstr(text, "灯2") != NULL ||
        strstr(text, "第二个灯") != NULL || strstr(text, "灯二") != NULL)
        led = 1;

    if (strstr(text, "开灯") != NULL || strstr(text, "打开灯") != NULL ||
        strstr(text, "把灯打开") != NULL)
        xz_light_set(led, 1);
    else if (strstr(text, "关灯") != NULL || strstr(text, "关闭灯") != NULL ||
             strstr(text, "把灯关") != NULL)
        xz_light_set(led, 0);
}

static void process_text(const char *json)
{
    char type[32] = "";

    if (g_verbose)
        printf("[xz] text: %s\n", json);

    if (xz_json_get_string(json, "type", type, sizeof(type)) != 0)
        return;

    if (strcmp(type, "hello") == 0)
        process_hello(json);
    else if (strcmp(type, "tts") == 0)
        process_tts(json);
    else if (strcmp(type, "stt") == 0)
        process_stt(json);
    else if (strcmp(type, "mcp") == 0)
        xz_mcp_handle(g_ws, json, g_session);
    else if (g_verbose)
        printf("[xz] unknown text type: %s\n", type);
}

static void send_downlink(const unsigned char *data, size_t len)
{
    struct sockaddr_in to;

    if (g_udp_out < 0) {
        g_udp_out = socket(AF_INET, SOCK_DGRAM, 0);
        if (g_udp_out < 0) {
            perror("[xz] downlink socket");
            return;
        }
    }

    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_port = htons((uint16_t)g_rx_port);
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sendto(g_udp_out, data, len, 0, (struct sockaddr *)&to, sizeof(to));
}

static void *uplink_thread(void *arg)
{
    int u;
    int on = 1;
    struct sockaddr_in addr;
    struct timeval tv;
    unsigned char buf[4096];

    (void)arg;

    u = socket(AF_INET, SOCK_DGRAM, 0);
    if (u < 0) {
        perror("[xz] uplink socket");
        return NULL;
    }

    setsockopt(u, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)g_tx_port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (bind(u, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        perror("[xz] bind uplink udp");
        close(u);
        return NULL;
    }

    tv.tv_sec = 0;
    tv.tv_usec = 500000;
    setsockopt(u, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    while (g_running) {
        ssize_t n = recvfrom(u, buf, sizeof(buf), 0, NULL, NULL);

        if (n <= 0)
            continue;
        if (!g_listening)
            continue;
        xz_ws_send_binary(g_ws, buf, (size_t)n);
    }

    close(u);
    return NULL;
}

static void *ctl_thread(void *arg)
{
    int u;
    int on = 1;
    struct sockaddr_in addr;
    struct timeval tv;
    char b;

    (void)arg;

    u = socket(AF_INET, SOCK_DGRAM, 0);
    if (u < 0) {
        perror("[xz] ctl socket");
        return NULL;
    }

    setsockopt(u, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)g_ctl_port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (bind(u, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        perror("[xz] bind vad ctl udp");
        close(u);
        return NULL;
    }

    tv.tv_sec = 0;
    tv.tv_usec = 500000;
    setsockopt(u, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    while (g_running) {
        int n = (int)recvfrom(u, &b, 1, 0, NULL, NULL);

        if (n == 1 && b == '1' && g_hello_done &&
            !g_listening && !g_tts_active) {
            xz_voice_emit(XZ_EV_LISTENING, NULL);
            start_listen();
        }
    }

    close(u);
    return NULL;
}

int xz_protocol_run(const xz_ota_result_t *ota, const char *hello,
                    int insecure, int verbose)
{
    xz_ws_t *ws;
    char err[256] = "";
    const char *ca;
    int rc;

    if (ota == NULL || ota->ws_url[0] == '\0')
        return -1;

    pthread_mutex_lock(&g_ws_lock);
    if (g_stop_requested) {
        pthread_mutex_unlock(&g_ws_lock);
        return 0;
    }
    pthread_mutex_unlock(&g_ws_lock);

    ca = xz_default_ca();
    ws = xz_ws_connect(ota->ws_url, ota->token, ota->device_mac,
                       ota->client_id, insecure, ca, verbose, err, sizeof(err));
    if (ws == NULL) {
        fprintf(stderr, "[xz] ws connect: %s\n", err);
        return -1;
    }

    pthread_mutex_lock(&g_ws_lock);
    if (g_stop_requested) {
        pthread_mutex_unlock(&g_ws_lock);
        xz_ws_request_stop(ws);
        xz_ws_close(ws);
        return 0;
    }
    g_ws = ws;
    g_running = 1;
    pthread_mutex_unlock(&g_ws_lock);

    g_verbose = verbose;
    g_listening = 0;
    g_tts_active = 0;
    g_hello_done = 0;
    g_session[0] = '\0';
    g_audio_started = 0;
    g_ctl_started = 0;
    g_tx_port = xz_env_port("SOUND_TX_PORT", XZ_AUDIO_TX_PORT);
    g_rx_port = xz_env_port("SOUND_RX_PORT", XZ_AUDIO_RX_PORT);
    g_ctl_port = xz_env_port("SOUND_CTL_PORT", XZ_AUDIO_CTL_PORT);

    printf("[xz] ws connected\n");

    if (pthread_create(&g_audio_tid, NULL, uplink_thread, NULL) == 0)
        g_audio_started = 1;
    else
        fprintf(stderr, "[xz] uplink thread failed\n");

    if (pthread_create(&g_ctl_tid, NULL, ctl_thread, NULL) == 0)
        g_ctl_started = 1;
    else
        fprintf(stderr, "[xz] ctl thread failed\n");

    if (hello != NULL && xz_ws_send_text(ws, hello) != 0)
        fprintf(stderr, "[xz] hello send failed\n");

    while (g_running) {
        int op = 0;
        unsigned char *p = NULL;
        size_t n = 0;

        rc = xz_ws_recv(ws, &op, &p, &n);
        if (rc == XZ_WS_RECV_TIMEOUT)
            continue;
        if (rc == 0) {
            printf("[xz] server closed\n");
            free(p);
            break;
        }
        if (rc < 0) {
            fprintf(stderr, "[xz] ws read failed\n");
            free(p);
            break;
        }

        if (op == 0x1)
            process_text((const char *)p);
        else if (op == 0x2)
            send_downlink(p, n);
        else if (verbose)
            printf("[xz] opcode 0x%x\n", op);
        free(p);
    }

    pthread_mutex_lock(&g_ws_lock);
    g_running = 0;
    g_ws = NULL;
    pthread_mutex_unlock(&g_ws_lock);

    if (g_audio_started)
        pthread_join(g_audio_tid, NULL);
    if (g_ctl_started)
        pthread_join(g_ctl_tid, NULL);

    if (g_udp_out >= 0) {
        close(g_udp_out);
        g_udp_out = -1;
    }

    xz_ws_close(ws);
    return 0;
}

void xz_protocol_request_stop(void)
{
    xz_ws_t *ws;

    pthread_mutex_lock(&g_ws_lock);
    g_stop_requested = 1;
    g_running = 0;
    ws = g_ws;
    if (ws != NULL)
        xz_ws_request_stop(ws);
    pthread_mutex_unlock(&g_ws_lock);
}

void xz_protocol_reset_stop(void)
{
    pthread_mutex_lock(&g_ws_lock);
    g_stop_requested = 0;
    g_running = 0;
    pthread_mutex_unlock(&g_ws_lock);
}
