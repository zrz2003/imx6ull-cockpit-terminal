/* Voice orchestrator: OTA, protocol session, reconnect and UI event queue. */
#define _POSIX_C_SOURCE 200809L

#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "xz_config.h"
#include "xz_ota.h"
#include "xz_protocol.h"
#include "xz_util.h"
#include "xz_voice.h"

#ifdef XZ_ENABLE_AUDIO
#include "xz_audio.h"
#else
#define xz_audio_start() 0
#define xz_audio_stop() ((void)0)
#define xz_audio_set_active(on) ((void)(on))
#endif

#define XZ_EVQ_LEN   32
#define XZ_EVQ_TEXT  256
#define XZ_HELLO_MAX 512

typedef struct {
    int ev;
    char text[XZ_EVQ_TEXT];
} xz_evq_item_t;

static pthread_mutex_t g_evq_lock = PTHREAD_MUTEX_INITIALIZER;
static xz_evq_item_t g_evq[XZ_EVQ_LEN];
static int g_evq_head = 0;
static int g_evq_tail = 0;

static volatile int g_stop = 0;
static volatile int g_running = 0;
static pthread_t g_thread;
static char g_hello[XZ_HELLO_MAX];

void xz_voice_emit(int ev, const char *text)
{
    pthread_mutex_lock(&g_evq_lock);

    g_evq[g_evq_tail].ev = ev;
    if (text != NULL)
        snprintf(g_evq[g_evq_tail].text, XZ_EVQ_TEXT, "%s", text);
    else
        g_evq[g_evq_tail].text[0] = '\0';

    g_evq_tail = (g_evq_tail + 1) % XZ_EVQ_LEN;
    if (g_evq_tail == g_evq_head)
        g_evq_head = (g_evq_head + 1) % XZ_EVQ_LEN;

    pthread_mutex_unlock(&g_evq_lock);
}

int xz_voice_poll(xz_event_t *ev, char *text, size_t textsz)
{
    int got = -1;

    pthread_mutex_lock(&g_evq_lock);
    if (g_evq_head != g_evq_tail) {
        if (ev != NULL)
            *ev = (xz_event_t)g_evq[g_evq_head].ev;
        if (text != NULL && textsz > 0)
            snprintf(text, textsz, "%s", g_evq[g_evq_head].text);
        g_evq_head = (g_evq_head + 1) % XZ_EVQ_LEN;
        got = 0;
    }
    pthread_mutex_unlock(&g_evq_lock);

    return got;
}

const char *xz_voice_device_mac(void)
{
    return xz_env_str("XZ_MAC", XZ_DEFAULT_MAC);
}

static void build_hello(void)
{
    const char *mcp = getenv("XZ_MCP");
    int mcp_on = !(mcp != NULL && mcp[0] == '0');

    snprintf(g_hello, sizeof(g_hello),
             "{"
             "\"type\":\"hello\","
             "\"version\":1,"
             "\"transport\":\"websocket\","
             "\"features\":{\"mcp\":%s},"
             "\"audio_params\":{"
             "\"format\":\"opus\","
             "\"sample_rate\":%d,"
             "\"channels\":%d,"
             "\"frame_duration\":%d"
             "}"
             "}",
             mcp_on ? "true" : "false",
             XZ_AUDIO_RATE, XZ_AUDIO_CHANNELS, XZ_AUDIO_FRAME_MS);
}

static void wait_ms(int ms)
{
    while (ms > 0 && !g_stop) {
        int step = ms > 100 ? 100 : ms;
        struct timespec ts;

        ts.tv_sec = step / 1000;
        ts.tv_nsec = (long)(step % 1000) * 1000000L;
        nanosleep(&ts, NULL);
        ms -= step;
    }
}

static void *voice_thread(void *arg)
{
    int fresh = 1;
    int short_sessions = 0;
    int verbose = xz_env_bool("XZ_VERBOSE", 0);
    int insecure = xz_env_bool("XZ_INSECURE", 0);
    int audio_started = 0;
    int backoff = XZ_RECONNECT_DELAY_SEC;
    xz_ota_result_t ota;

    (void)arg;
    memset(&ota, 0, sizeof(ota));

    printf("[xz] start, MAC=%s\n", xz_voice_device_mac());
    build_hello();

#ifndef XZ_ENABLE_AUDIO
    xz_voice_emit(XZ_EV_ERROR, "当前版本未启用音频，只显示字幕（XZ_ENABLE_AUDIO=OFF）");
#endif

    while (!g_stop) {
        if (fresh) {
            int rc;

            xz_voice_emit(XZ_EV_ACTIVATING, NULL);
            printf("[xz] activating\n");
            rc = xz_ota_activate(&ota, insecure, verbose);
            if (g_stop)
                break;
            if (rc != 0) {
                xz_voice_emit(XZ_EV_ERROR, "激活失败，3 秒后重试");
                wait_ms(XZ_ACTIVATE_RETRY_SEC * 1000);
                continue;
            }
            fresh = 0;
        }

        if (ota.ws_url[0] == '\0') {
            xz_voice_emit(XZ_EV_ERROR, "没有拿到 WebSocket 地址（设备可能未绑定）");
            fresh = 1;
            wait_ms(XZ_WS_WAIT_MS);
            continue;
        }

        if (!audio_started) {
            if (xz_audio_start() == 0) {
                audio_started = 1;
            } else {
                xz_voice_emit(XZ_EV_ERROR, "音频设备打开失败，只能看文字");
            }
        }

        xz_voice_emit(XZ_EV_CONNECTING, NULL);
        printf("[xz] connecting\n");
        xz_audio_set_active(1);

        {
            time_t t0 = time(NULL);
            int rc = xz_protocol_run(&ota, g_hello, insecure, verbose);
            long lasted = (long)(time(NULL) - t0);

            xz_audio_set_active(0);
            if (g_stop)
                break;

            if (rc != 0 || lasted < XZ_SHORT_SESSION_SEC) {
                short_sessions++;
                if (rc != 0 || short_sessions >= XZ_SHORT_LIMIT) {
                    printf("[xz] reactivating after short session\n");
                    xz_voice_emit(XZ_EV_ERROR, "连接被拒绝，重新激活后重试");
                    fresh = 1;
                    short_sessions = 0;
                    backoff = XZ_RECONNECT_DELAY_SEC;
                } else {
                    printf("[xz] short session %lds, retry %d/%d in %ds\n",
                           lasted, short_sessions, XZ_SHORT_LIMIT, backoff);
                    xz_voice_emit(XZ_EV_ERROR, "连接很快就断了，正在重试");
                    backoff *= 2;
                    if (backoff > XZ_RECONNECT_MAX_SEC)
                        backoff = XZ_RECONNECT_MAX_SEC;
                }
            } else {
                short_sessions = 0;
                backoff = XZ_RECONNECT_DELAY_SEC;
                printf("[xz] session ended, reconnect in %ds\n", backoff);
            }
        }

        wait_ms(backoff * 1000);
    }

    if (audio_started)
        xz_audio_stop();

    printf("[xz] stopped\n");
    g_running = 0;
    xz_voice_emit(XZ_EV_STOPPED, NULL);
    return NULL;
}

int xz_voice_start(void)
{
    if (g_running)
        return -1;

    signal(SIGPIPE, SIG_IGN);
    g_stop = 0;

    pthread_mutex_lock(&g_evq_lock);
    g_evq_head = g_evq_tail = 0;
    pthread_mutex_unlock(&g_evq_lock);

    xz_protocol_reset_stop();

    g_running = 1;
    if (pthread_create(&g_thread, NULL, voice_thread, NULL) != 0) {
        printf("[xz] create voice thread failed\n");
        g_running = 0;
        return -1;
    }
    pthread_detach(g_thread);

    return 0;
}

void xz_voice_stop(void)
{
    if (!g_running)
        return;

    g_stop = 1;
    xz_protocol_request_stop();
}

int xz_voice_is_running(void)
{
    return g_running;
}
