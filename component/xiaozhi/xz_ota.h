/* Xiaozhi OTA activation. */
#ifndef XZ_OTA_H
#define XZ_OTA_H

typedef struct {
    char ws_url[256];
    char token[1024];
    char client_id[64];
    char device_mac[32];
} xz_ota_result_t;

int xz_ota_activate(xz_ota_result_t *out, int insecure, int verbose);

#endif /* XZ_OTA_H */
