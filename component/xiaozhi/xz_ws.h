/* RFC6455 WebSocket client transport. */
#ifndef XZ_WS_H
#define XZ_WS_H

#include <stddef.h>

typedef struct xz_ws xz_ws_t;

xz_ws_t *xz_ws_connect(const char *url, const char *token,
                       const char *device_id, const char *client_id,
                       int insecure, const char *ca_file, int verbose,
                       char *err, size_t errsz);

int xz_ws_send_text(xz_ws_t *ws, const char *text);
int xz_ws_send_binary(xz_ws_t *ws, const void *data, size_t len);

/* Returns 1 for a message, 0 for peer close, XZ_WS_RECV_TIMEOUT, or -1. */
int xz_ws_recv(xz_ws_t *ws, int *opcode, unsigned char **data, size_t *len);

void xz_ws_request_stop(xz_ws_t *ws);
void xz_ws_close(xz_ws_t *ws);

#endif /* XZ_WS_H */
