/* Adaptive voice activity detector. */
#include <stddef.h>

#include "xz_config.h"
#include "xz_vad.h"

void xz_vad_init(xz_vad_t *v, int fixed_threshold)
{
    v->noise_floor = 300;
    v->mean = 0;
    v->hang = 0;
    v->speech_run = 0;
    v->fixed_threshold = fixed_threshold;
}

int xz_vad_process(xz_vad_t *v, const int16_t *frame, int samples)
{
    long long acc = 0;
    long long mean;
    int i;
    int speech;
    int flags = 0;

    if (v == NULL || frame == NULL || samples <= 0)
        return 0;

    for (i = 0; i < samples; i++)
        acc += (long long)frame[i] * frame[i];
    mean = acc / samples;
    v->mean = mean;

    if (v->fixed_threshold > 0)
        speech = mean > (long long)v->fixed_threshold * v->fixed_threshold;
    else
        speech = mean > v->noise_floor * 4 + 400;

    if (speech) {
        v->hang = XZ_AUDIO_HANG_FRAMES;
        if (++v->speech_run > 300) {
            v->hang = 0;
            v->speech_run = 0;
            v->noise_floor = mean;
            flags |= XZ_VAD_RECALIBRATED;
        }
    } else {
        v->speech_run = 0;
        if (v->hang > 0)
            v->hang--;
        if (mean < v->noise_floor)
            v->noise_floor = mean;
        else
            v->noise_floor += (mean - v->noise_floor) / 2000;
        if (v->noise_floor < 50)
            v->noise_floor = 50;
        if (v->noise_floor > 3000)
            v->noise_floor = 3000;
    }

    if (v->hang > 0)
        flags |= XZ_VAD_SPEECH;
    return flags;
}
