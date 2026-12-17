/* ALSA capture/playback, Opus codec, UDP bridge and VAD. */
#ifndef XZ_AUDIO_H
#define XZ_AUDIO_H

int xz_audio_start(void);
void xz_audio_stop(void);
void xz_audio_set_active(int on);

#endif /* XZ_AUDIO_H */
