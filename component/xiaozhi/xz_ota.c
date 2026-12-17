/* Xiaozhi OTA activation. */
#define _POSIX_C_SOURCE 200809L

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <curl/curl.h>

#include "xz_config.h"
#include "xz_json.h"
#include "xz_ota.h"
#include "xz_util.h"

#define XZ_OTA_CHIP         "imx6ull"
#define XZ_OTA_APP          "xiaozhi"
#define XZ_OTA_VERSION      "1.0.0"
#define XZ_OTA_BOARD        "100ask-imx6ull"
#define XZ_OTA_MANUFACTURER "100ask"

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} xz_resp_t;

static pthread_once_t g_curl_once = PTHREAD_ONCE_INIT;
static int g_curl_rc = CURLE_OK;

static void curl_init_once(void)
{
    g_curl_rc = curl_global_init(CURL_GLOBAL_DEFAULT);
}

static int resp_init(xz_resp_t *resp, size_t cap)
{
    resp->data = (char *)malloc(cap);
    if (resp->data == NULL) {
        resp->len = 0;
        resp->cap = 0;
        return -1;
    }
    resp->data[0] = '\0';
    resp->len = 0;
    resp->cap = cap;
    return 0;
}

static void resp_free(xz_resp_t *resp)
{
    free(resp->data);
    resp->data = NULL;
    resp->len = 0;
    resp->cap = 0;
}

static size_t write_cb(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    xz_resp_t *resp = (xz_resp_t *)userdata;
    size_t chunk = size * nmemb;

    if (resp->len + chunk + 1 > resp->cap) {
        size_t cap = resp->cap > 0 ? resp->cap : 4096;
        char *p;

        while (cap < resp->len + chunk + 1)
            cap *= 2;

        p = (char *)realloc(resp->data, cap);
        if (p == NULL)
            return 0;
        resp->data = p;
        resp->cap = cap;
    }

    memcpy(resp->data + resp->len, ptr, chunk);
    resp->len += chunk;
    resp->data[resp->len] = '\0';
    return chunk;
}

static void report_curl_error(CURL *curl, CURLcode rc, const char *errbuf)
{
    char *primary_ip = NULL;

    fprintf(stderr, "[xz] OTA request failed: %s (%d)\n",
            curl_easy_strerror(rc), (int)rc);
    if (errbuf != NULL && errbuf[0] != '\0')
        fprintf(stderr, "     %s\n", errbuf);
    curl_easy_getinfo(curl, CURLINFO_PRIMARY_IP, &primary_ip);
    if (primary_ip != NULL)
        fprintf(stderr, "     ip: %s\n", primary_ip);
}

static void build_ota_json(const char *mac, const char *uuid,
                           char *buf, size_t cap)
{
    static const char *elf_sha256 =
        "0000000000000000000000000000000000000000000000000000000000000000";

    snprintf(buf, cap,
        "{\n"
        "  \"version\": 2,\n"
        "  \"language\": \"zh-CN\",\n"
        "  \"flash_size\": 0,\n"
        "  \"minimum_free_heap_size\": \"0\",\n"
        "  \"mac_address\": \"%s\",\n"
        "  \"uuid\": \"%s\",\n"
        "  \"chip_model_name\": \"%s\",\n"
        "  \"chip_info\": {\"model\": 0, \"cores\": 1, \"revision\": 0, \"features\": 0},\n"
        "  \"application\": {\n"
        "    \"name\": \"%s\",\n"
        "    \"version\": \"%s\",\n"
        "    \"compile_time\": \"" __DATE__ " " __TIME__ "\",\n"
        "    \"idf_version\": \"n/a\",\n"
        "    \"elf_sha256\": \"%s\"\n"
        "  },\n"
        "  \"partition_table\": [],\n"
        "  \"ota\": {\"label\": \"linux\"},\n"
        "  \"display\": {\"monochrome\": false, \"width\": 0, \"height\": 0},\n"
        "  \"board\": {\"type\": \"%s\", \"name\": \"%s\", \"manufacturer\": \"%s\","
        " \"ssid\": \"\", \"rssi\": 0, \"channel\": 0, \"ip\": \"0.0.0.0\","
        " \"mac\": \"%s\"},\n"
        "  \"protocol\": {\"features\": {\"mcp\": false, \"udp_probe\": false,"
        " \"aec\": false}}\n"
        "}\n",
        mac, uuid, XZ_OTA_CHIP,
        XZ_OTA_APP, XZ_OTA_VERSION, elf_sha256,
        XZ_OTA_BOARD, XZ_OTA_BOARD, XZ_OTA_MANUFACTURER, mac);
}

static int ota_post(const char *mac, const char *uuid, const char *body,
                    xz_resp_t *resp, long *status,
                    int insecure, int verbose)
{
    CURL *curl;
    struct curl_slist *headers = NULL;
    char line[320];
    char errbuf[CURL_ERROR_SIZE];
    CURLcode rc;
    long http_code = 0;
    const char *ca = xz_default_ca();

    errbuf[0] = '\0';
    *status = 0;

    if (resp_init(resp, 8192) != 0) {
        fprintf(stderr, "[xz] OTA: out of memory\n");
        return -1;
    }

    curl = curl_easy_init();
    if (curl == NULL) {
        fprintf(stderr, "[xz] OTA: curl_easy_init failed\n");
        resp_free(resp);
        return -1;
    }

    snprintf(line, sizeof(line), "Content-Type: application/json");
    headers = curl_slist_append(headers, line);
    snprintf(line, sizeof(line), "Device-Id: %s", mac);
    headers = curl_slist_append(headers, line);
    snprintf(line, sizeof(line), "Client-Id: %s", uuid);
    headers = curl_slist_append(headers, line);
    snprintf(line, sizeof(line), "Activation-Version: 1");
    headers = curl_slist_append(headers, line);
    snprintf(line, sizeof(line), "Accept-Language: zh-CN");
    headers = curl_slist_append(headers, line);
    snprintf(line, sizeof(line), "User-Agent: %s", XZ_OTA_USER_AGENT);
    headers = curl_slist_append(headers, line);

    if (headers == NULL) {
        fprintf(stderr, "[xz] OTA: curl header allocation failed\n");
        curl_easy_cleanup(curl);
        resp_free(resp);
        return -1;
    }

    curl_easy_setopt(curl, CURLOPT_URL, XZ_OTA_URL);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)strlen(body));
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, XZ_OTA_CONNECT_TIMEOUT_SEC);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, XZ_OTA_TOTAL_TIMEOUT_SEC);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, resp);
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errbuf);

    if (insecure) {
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    } else if (ca != NULL) {
        curl_easy_setopt(curl, CURLOPT_CAINFO, ca);
    }
    if (verbose)
        curl_easy_setopt(curl, CURLOPT_VERBOSE, 1L);

    rc = curl_easy_perform(curl);
    if (rc != CURLE_OK) {
        report_curl_error(curl, rc, errbuf);
        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
        resp_free(resp);
        return -1;
    }

    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
    *status = http_code;
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return 0;
}

int xz_ota_activate(xz_ota_result_t *out, int insecure, int verbose)
{
    char body[2048];
    char code[64];
    char message[256];
    char ws_url[256];
    char token[1024];
    xz_resp_t resp;
    long status = 0;
    int got_code = 0;
    int got_ws = 0;
    const char *mac;

    if (out == NULL)
        return -1;
    memset(out, 0, sizeof(*out));

    mac = xz_env_str("XZ_MAC", XZ_DEFAULT_MAC);
    snprintf(out->device_mac, sizeof(out->device_mac), "%s", mac);
    xz_mac_to_uuid(mac, out->client_id, sizeof(out->client_id));
    build_ota_json(out->device_mac, out->client_id, body, sizeof(body));

    pthread_once(&g_curl_once, curl_init_once);
    if (g_curl_rc != CURLE_OK) {
        fprintf(stderr, "[xz] OTA: curl_global_init failed\n");
        return -1;
    }

    if (ota_post(out->device_mac, out->client_id, body, &resp, &status,
                 insecure, verbose) != 0)
        return -1;

    if (verbose)
        printf("[xz] OTA response (HTTP %ld):\n%.*s\n",
               status, (int)(resp.len > 2000 ? 2000 : resp.len), resp.data);

    code[0] = '\0';
    message[0] = '\0';
    if (xz_json_get_object_string(resp.data, "activation", "code",
                                  code, sizeof(code)) == 0) {
        got_code = 1;
        xz_json_get_object_string(resp.data, "activation", "message",
                                  message, sizeof(message));
    }

    ws_url[0] = '\0';
    token[0] = '\0';
    if (xz_json_get_object_string(resp.data, "websocket", "url",
                                  ws_url, sizeof(ws_url)) == 0) {
        got_ws = 1;
        xz_json_get_object_string(resp.data, "websocket", "token",
                                  token, sizeof(token));
        snprintf(out->ws_url, sizeof(out->ws_url), "%s", ws_url);
        snprintf(out->token, sizeof(out->token), "%s", token);
    }

    if (got_code) {
        printf("[xz] 激活码: %s", code);
        if (message[0] != '\0')
            printf("（%s）", message);
        printf("\n[xz] 请在 https://xiaozhi.me 输入激活码完成绑定\n");
    }
    if (got_ws && got_code)
        printf("[xz] 设备尚未绑定，当前 WebSocket 配置可能不可用\n");
    else if (got_ws)
        printf("[xz] OTA 成功\n");
    else if (!got_code)
        fprintf(stderr, "[xz] OTA: unexpected response (HTTP %ld)\n", status);

    resp_free(&resp);
    return (got_code || got_ws) ? 0 : 1;
}
