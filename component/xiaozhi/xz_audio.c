/* ALSA capture/playback, Opus codec, UDP bridge and VAD. */
#define _GNU_SOURCE
#define _POSIX_C_SOURCE 200809L

#include <alsa/asoundlib.h>
#include <opus/opus.h>

#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "xz_audio.h"
#include "xz_config.h"
#include "xz_util.h"
#include "xz_vad.h"
#include "xz_voice.h"

static volatile int stop_requested = 0;
static volatile int g_audio_active = 0;
static pthread_t g_record_tid;
static pthread_t g_play_tid;
static int g_audio_on = 0;

void xz_audio_set_active(int on)
{
    g_audio_active = on ? 1 : 0;
}

static const char *pcm_device(void)
{
    return xz_env_str("SOUND_DEVICE", XZ_AUDIO_DEVICE);
}

static int capture_setup(snd_pcm_t *pcm)
{
    snd_pcm_hw_params_t *hw;
    snd_pcm_sw_params_t *sw;
    snd_pcm_uframes_t period = XZ_AUDIO_FRAME_SAMPLES;
    snd_pcm_uframes_t buffer = XZ_AUDIO_BUFFER_SAMPLES;
    unsigned int rate = XZ_AUDIO_RATE;
    int err;

    snd_pcm_hw_params_alloca(&hw);

    err = snd_pcm_hw_params_any(pcm, hw);
    if (err < 0)
        goto error;

    err = snd_pcm_hw_params_set_access(pcm, hw, SND_PCM_ACCESS_RW_INTERLEAVED);
    if (err < 0)
        goto error;

    err = snd_pcm_hw_params_set_format(pcm, hw, SND_PCM_FORMAT_S16_LE);
    if (err < 0)
        goto error;

    err = snd_pcm_hw_params_set_channels(pcm, hw, XZ_AUDIO_CHANNELS);
    if (err < 0)
        goto error;

    err = snd_pcm_hw_params_set_rate(pcm, hw, rate, 0);
    if (err < 0)
        goto error;

    err = snd_pcm_hw_params_set_period_size_near(pcm, hw, &period, 0);
    if (err < 0)
        goto error;

    err = snd_pcm_hw_params_set_buffer_size_near(pcm, hw, &buffer);
    if (err < 0)
        goto error;

    err = snd_pcm_hw_params(pcm, hw);
    if (err < 0)
        goto error;

    snd_pcm_sw_params_alloca(&sw);
    err = snd_pcm_sw_params_current(pcm, sw);
    if (err < 0)
        goto error;

    err = snd_pcm_sw_params_set_start_threshold(pcm, sw, 1);
    if (err < 0)
        goto error;

    err = snd_pcm_sw_params_set_avail_min(pcm, sw, period);
    if (err < 0)
        goto error;

    err = snd_pcm_sw_params(pcm, sw);
    if (err < 0)
        goto error;

    if (snd_pcm_state(pcm) != SND_PCM_STATE_PREPARED) {
        err = snd_pcm_prepare(pcm);
        if (err < 0)
            goto error;
    }
    return 0;

error:
    fprintf(stderr, "[audio] capture setup: %s\n", snd_strerror(err));
    return -1;
}

static int playback_setup(snd_pcm_t *pcm)
{
    int err;

    err = snd_pcm_set_params(pcm, SND_PCM_FORMAT_S16_LE,
                             SND_PCM_ACCESS_RW_INTERLEAVED,
                             XZ_AUDIO_CHANNELS, XZ_AUDIO_RATE, 1, 240000);
    if (err < 0) {
        fprintf(stderr, "[audio] playback setup: %s\n", snd_strerror(err));
        return -1;
    }

    if (snd_pcm_state(pcm) != SND_PCM_STATE_PREPARED) {
        err = snd_pcm_prepare(pcm);
        if (err < 0) {
            fprintf(stderr, "[audio] playback prepare: %s\n", snd_strerror(err));
            return -1;
        }
    }
    return 0;
}

static int udp_send_open(struct sockaddr_in *dst, int port)
{
    int fd = socket(AF_INET, SOCK_DGRAM, 0);

    if (fd < 0) {
        fprintf(stderr, "[audio] udp socket: %s\n", strerror(errno));
        return -1;
    }

    memset(dst, 0, sizeof(*dst));
    dst->sin_family = AF_INET;
    dst->sin_port = htons((uint16_t)port);
    dst->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return fd;
}

static int udp_recv_open(int port)
{
    int fd;
    int on = 1;
    struct timeval tv;
    struct sockaddr_in addr;

    fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        fprintf(stderr, "[audio] udp socket: %s\n", strerror(errno));
        return -1;
    }

    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));

    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        fprintf(stderr, "[audio] bind udp %d: %s\n", port, strerror(errno));
        close(fd);
        return -1;
    }

    tv.tv_sec = 0;
    tv.tv_usec = XZ_AUDIO_UDP_TIMEOUT_MS * 1000;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    return fd;
}

static int record_opus(void)
{
    int err;
    int rc = 1;
    int failed = 0;
    int sock = -1;
    int ctl = -1;
    int tx_port = xz_env_port("SOUND_TX_PORT", XZ_AUDIO_TX_PORT);
    int ctl_port = xz_env_port("SOUND_CTL_PORT", XZ_AUDIO_CTL_PORT);
    int vad_thr = xz_env_int("SOUND_VAD", 0);
    xz_vad_t vad;
    snd_pcm_t *pcm = NULL;
    OpusEncoder *encoder = NULL;
    struct sockaddr_in dst;
    struct sockaddr_in ctl_dst;
    int16_t frame[XZ_AUDIO_FRAME_SAMPLES];
    unsigned char packet[XZ_AUDIO_MAX_PACKET];
    size_t filled = 0;
    const char *dev = pcm_device();

    if (vad_thr < 0)
        vad_thr = 0;

    err = snd_pcm_open(&pcm, dev, SND_PCM_STREAM_CAPTURE, 0);
    if (err < 0) {
        fprintf(stderr, "[audio] open capture \"%s\": %s\n", dev, snd_strerror(err));
        xz_voice_emit(XZ_EV_ERROR, "麦克风打开失败，检查 SOUND_DEVICE / 混音器");
        return 1;
    }

    if (capture_setup(pcm) != 0)
        goto out;

    encoder = opus_encoder_create(XZ_AUDIO_RATE, XZ_AUDIO_CHANNELS,
                                  OPUS_APPLICATION_AUDIO, &err);
    if (encoder == NULL || err != OPUS_OK) {
        fprintf(stderr, "[audio] opus encoder: %s\n", opus_strerror(err));
        goto out;
    }

    sock = udp_send_open(&dst, tx_port);
    if (sock < 0)
        goto out;

    ctl = udp_send_open(&ctl_dst, ctl_port);
    if (ctl < 0)
        goto out;

    xz_vad_init(&vad, vad_thr);
    printf("[audio] capture %d Hz, Opus -> udp %d, vad -> udp %d (%s)\n",
           XZ_AUDIO_RATE, tx_port, ctl_port,
           vad_thr > 0 ? "fixed" : "adaptive");

    while (!stop_requested) {
        snd_pcm_sframes_t got;
        int vad_flags;
        int speech;
        char flag;

        got = snd_pcm_readi(pcm, frame + filled,
                            (snd_pcm_uframes_t)(XZ_AUDIO_FRAME_SAMPLES - filled));
        if (got < 0) {
            if (stop_requested)
                break;

            got = snd_pcm_recover(pcm, (int)got, 1);
            if (got < 0) {
                fprintf(stderr, "[audio] record: %s\n", snd_strerror((int)got));
                failed = 1;
                break;
            }
            continue;
        }

        if (got == 0)
            continue;

        filled += (size_t)got;
        if (filled < XZ_AUDIO_FRAME_SAMPLES)
            continue;

        vad_flags = xz_vad_process(&vad, frame, XZ_AUDIO_FRAME_SAMPLES);
        speech = (vad_flags & XZ_VAD_SPEECH) != 0;
        if ((vad_flags & XZ_VAD_RECALIBRATED) && g_audio_active)
            printf("[vad] long speech, recalibrated (mean=%lld)\n", vad.mean);

        flag = speech ? '1' : '0';
        if (!g_audio_active) {
            filled = 0;
            continue;
        }

        sendto(ctl, &flag, 1, 0, (struct sockaddr *)&ctl_dst, sizeof(ctl_dst));

        if (!speech) {
            filled = 0;
            continue;
        }

        err = opus_encode(encoder, frame, XZ_AUDIO_FRAME_SAMPLES,
                          packet, (opus_int32)sizeof(packet));
        if (err < 0) {
            fprintf(stderr, "[audio] opus encode: %s\n", opus_strerror(err));
            failed = 1;
            break;
        }

        if (sendto(sock, packet, (size_t)err, 0,
                   (struct sockaddr *)&dst, sizeof(dst)) != err) {
            if (errno == EINTR && stop_requested)
                break;

            fprintf(stderr, "[audio] udp send: %s\n", strerror(errno));
            failed = 1;
            break;
        }
        filled = 0;
    }
    rc = failed ? 1 : 0;

out:
    if (sock >= 0)
        close(sock);
    if (ctl >= 0)
        close(ctl);
    if (encoder != NULL)
        opus_encoder_destroy(encoder);
    if (pcm != NULL) {
        snd_pcm_drop(pcm);
        snd_pcm_close(pcm);
    }
    return rc;
}

static int write_pcm(snd_pcm_t *pcm, const int16_t *buf, int samples)
{
    int written = 0;

    while (written < samples) {
        snd_pcm_sframes_t n = snd_pcm_writei(
            pcm, buf + written, (snd_pcm_uframes_t)(samples - written));

        if (n < 0) {
            n = snd_pcm_recover(pcm, (int)n, 1);
            if (n < 0) {
                fprintf(stderr, "[audio] playback: %s\n", snd_strerror((int)n));
                return -1;
            }
            continue;
        }
        if (n == 0)
            continue;
        written += (int)n;
    }
    return 0;
}

static int play_opus(void)
{
    int err;
    int rc = 1;
    int failed = 0;
    int sock = -1;
    int rx_port = xz_env_port("SOUND_RX_PORT", XZ_AUDIO_RX_PORT);
    snd_pcm_t *pcm = NULL;
    OpusDecoder *decoder = NULL;
    int16_t pcmbuf[XZ_AUDIO_MAX_DECODE_SAMPLES];
    unsigned char packet[XZ_AUDIO_MAX_PACKET];
    const char *dev = pcm_device();

    err = snd_pcm_open(&pcm, dev, SND_PCM_STREAM_PLAYBACK, 0);
    if (err < 0) {
        fprintf(stderr, "[audio] open playback \"%s\": %s\n", dev, snd_strerror(err));
        xz_voice_emit(XZ_EV_ERROR, "喇叭打开失败，检查 SOUND_DEVICE / 音量控件");
        return 1;
    }

    if (playback_setup(pcm) != 0)
        goto out;

    decoder = opus_decoder_create(XZ_AUDIO_RATE, XZ_AUDIO_CHANNELS, &err);
    if (decoder == NULL || err != OPUS_OK) {
        fprintf(stderr, "[audio] opus decoder: %s\n", opus_strerror(err));
        goto out;
    }

    sock = udp_recv_open(rx_port);
    if (sock < 0)
        goto out;

    printf("[audio] playback udp %d\n", rx_port);

    for (;;) {
        ssize_t len;
        int samples;

        if (stop_requested)
            break;

        len = recvfrom(sock, packet, sizeof(packet), 0, NULL, NULL);
        if (len < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
                continue;

            fprintf(stderr, "[audio] udp recv: %s\n", strerror(errno));
            failed = 1;
            break;
        }
        if (len == 0)
            continue;

        samples = opus_decode(decoder, packet, (opus_int32)len,
                              pcmbuf, XZ_AUDIO_MAX_DECODE_SAMPLES, 0);
        if (samples < 0) {
            fprintf(stderr, "[audio] opus decode: %s\n", opus_strerror(samples));
            continue;
        }

        if (write_pcm(pcm, pcmbuf, samples) != 0) {
            failed = 1;
            break;
        }
    }

    snd_pcm_drain(pcm);
    rc = failed ? 1 : 0;

out:
    if (sock >= 0)
        close(sock);
    if (decoder != NULL)
        opus_decoder_destroy(decoder);
    if (pcm != NULL)
        snd_pcm_close(pcm);
    return rc;
}

static void *record_thread(void *arg)
{
    (void)arg;
    record_opus();
    return NULL;
}

static void *play_thread(void *arg)
{
    (void)arg;
    play_opus();
    return NULL;
}

int xz_audio_start(void)
{
    if (g_audio_on)
        return 0;

    stop_requested = 0;

    if (pthread_create(&g_record_tid, NULL, record_thread, NULL) != 0) {
        fprintf(stderr, "[audio] create record thread failed\n");
        return -1;
    }

    if (pthread_create(&g_play_tid, NULL, play_thread, NULL) != 0) {
        fprintf(stderr, "[audio] create play thread failed\n");
        stop_requested = 1;
        pthread_join(g_record_tid, NULL);
        return -1;
    }

    g_audio_on = 1;
    return 0;
}

void xz_audio_stop(void)
{
    if (!g_audio_on)
        return;

    stop_requested = 1;

#ifdef __GLIBC__
    {
        struct timespec ts;
        int i;

        for (i = 0; i < 2; i++) {
            clock_gettime(CLOCK_REALTIME, &ts);
            ts.tv_sec += 2;

            if (pthread_timedjoin_np(i == 0 ? g_record_tid : g_play_tid,
                                     NULL, &ts) != 0) {
                printf("[audio] thread %d did not exit in 2s, detaching\n", i);
                pthread_detach(i == 0 ? g_record_tid : g_play_tid);
            }
        }
    }
#else
    pthread_join(g_record_tid, NULL);
    pthread_join(g_play_tid, NULL);
#endif

    g_audio_on = 0;
}
