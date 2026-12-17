/* Public API for the xiaozhi voice component. */
#ifndef _XZ_VOICE_H_
#define _XZ_VOICE_H_

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    XZ_EV_NONE = 0,
    XZ_EV_ACTIVATING,
    XZ_EV_CONNECTING,
    XZ_EV_READY,
    XZ_EV_LISTENING,
    XZ_EV_THINKING,
    XZ_EV_SPEAKING,
    XZ_EV_USER_TEXT,
    XZ_EV_REPLY_TEXT,
    XZ_EV_ERROR,
    XZ_EV_STOPPED
} xz_event_t;

int xz_voice_start(void);
void xz_voice_stop(void);
int xz_voice_is_running(void);

/* Non-blocking: 0 = event returned, -1 = queue empty. text may be NULL. */
int xz_voice_poll(xz_event_t *ev, char *text, size_t textsz);

const char *xz_voice_device_mac(void);
void xz_voice_emit(int ev, const char *text);

#ifdef __cplusplus
}
#endif

#endif /* _XZ_VOICE_H_ */
