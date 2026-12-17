/* Shared constants for the xiaozhi voice component. */
#ifndef XZ_CONFIG_H
#define XZ_CONFIG_H

#define XZ_DEFAULT_MAC                 "02:00:00:00:11:03"

#define XZ_OTA_URL                     "https://api.tenclass.net/xiaozhi/ota/"
#define XZ_OTA_CONNECT_TIMEOUT_SEC     10
#define XZ_OTA_TOTAL_TIMEOUT_SEC       20
#define XZ_OTA_USER_AGENT              "weidongshan1"

#define XZ_DEFAULT_WS_URL              "wss://api.tenclass.net/xiaozhi/v1/"
#define XZ_WS_USER_AGENT               "xz-voice/1.0"
#define XZ_WS_SUBPROTOCOL              "xiaozhi-protocol"
#define XZ_WS_PROTOCOL_VERSION         1
#define XZ_WS_RECV_TIMEOUT             (-2)
#define XZ_WS_RECV_TIMEOUT_SEC         5
#define XZ_WS_MAX_PAYLOAD              (1024 * 1024)

#define XZ_AUDIO_RATE                  16000
#define XZ_AUDIO_CHANNELS              1
#define XZ_AUDIO_FRAME_MS              60
#define XZ_AUDIO_FRAME_SAMPLES         (XZ_AUDIO_RATE * XZ_AUDIO_FRAME_MS / 1000)
#define XZ_AUDIO_BUFFER_SAMPLES        (XZ_AUDIO_FRAME_SAMPLES * 4)
#define XZ_AUDIO_MAX_PACKET            4000
#define XZ_AUDIO_MAX_DECODE_SAMPLES    5760
#define XZ_AUDIO_DEVICE                "default"
#define XZ_AUDIO_HANG_FRAMES           8
#define XZ_AUDIO_TX_PORT               5555
#define XZ_AUDIO_RX_PORT               5556
#define XZ_AUDIO_CTL_PORT              5557
#define XZ_AUDIO_UDP_TIMEOUT_MS        200

#define XZ_ACTIVATE_RETRY_SEC          3
#define XZ_RECONNECT_DELAY_SEC         1
#define XZ_RECONNECT_MAX_SEC           8
#define XZ_SHORT_SESSION_SEC           3
#define XZ_SHORT_LIMIT                 3
#define XZ_WS_WAIT_MS                  2000

#endif /* XZ_CONFIG_H */
