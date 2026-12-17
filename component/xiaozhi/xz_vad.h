/* Adaptive voice activity detector. */
#ifndef XZ_VAD_H
#define XZ_VAD_H

#include <stdint.h>

#define XZ_VAD_SPEECH        1
#define XZ_VAD_RECALIBRATED  2

typedef struct {
    long long noise_floor;
    long long mean;
    int hang;
    int speech_run;
    int fixed_threshold;
} xz_vad_t;

void xz_vad_init(xz_vad_t *v, int fixed_threshold);
int xz_vad_process(xz_vad_t *v, const int16_t *frame, int samples);

#endif /* XZ_VAD_H */
