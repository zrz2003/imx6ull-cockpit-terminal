/* Xiaozhi WebSocket session and protocol handling. */
#ifndef XZ_PROTOCOL_H
#define XZ_PROTOCOL_H

#include "xz_ota.h"

int xz_protocol_run(const xz_ota_result_t *ota, const char *hello,
                    int insecure, int verbose);
void xz_protocol_request_stop(void);
void xz_protocol_reset_stop(void);

#endif /* XZ_PROTOCOL_H */
