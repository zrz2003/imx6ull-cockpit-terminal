/* RFC6455 WebSocket client transport. */
#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#ifdef WS_TLS
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#endif

#include "xz_config.h"
#include "xz_ws.h"

struct xz_ws {
    int sock;
    int tls;
    int verbose;
    int stop_requested;
    int close_sent;
    pthread_mutex_t send_lock;
#ifdef WS_TLS
    SSL_CTX *ctx;
    SSL *ssl;
#endif
};

typedef struct {
    char host[128];
    char port[16];
    char path[256];
    int tls;
} xz_url_t;

typedef struct {
    uint32_t state[5];
    uint32_t bitcount;
    unsigned char buf[64];
    size_t buflen;
} sha1_ctx;

static uint32_t rol32(uint32_t v, int n)
{
    return (v << n) | (v >> (32 - n));
}

static void sha1_block(sha1_ctx *ctx, const unsigned char *p)
{
    uint32_t w[80];
    uint32_t a, b, c, d, e;
    int i;

    for (i = 0; i < 16; i++) {
        w[i] = ((uint32_t)p[i * 4] << 24) | ((uint32_t)p[i * 4 + 1] << 16) |
               ((uint32_t)p[i * 4 + 2] << 8) | (uint32_t)p[i * 4 + 3];
    }
    for (i = 16; i < 80; i++)
        w[i] = rol32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

    a = ctx->state[0];
    b = ctx->state[1];
    c = ctx->state[2];
    d = ctx->state[3];
    e = ctx->state[4];

    for (i = 0; i < 80; i++) {
        uint32_t f, k, t;

        if (i < 20) {
            f = (b & c) | ((~b) & d);
            k = 0x5A827999u;
        } else if (i < 40) {
            f = b ^ c ^ d;
            k = 0x6ED9EBA1u;
        } else if (i < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8F1BBCDCu;
        } else {
            f = b ^ c ^ d;
            k = 0xCA62C1D6u;
        }

        t = rol32(a, 5) + f + e + k + w[i];
        e = d;
        d = c;
        c = rol32(b, 30);
        b = a;
        a = t;
    }

    ctx->state[0] += a;
    ctx->state[1] += b;
    ctx->state[2] += c;
    ctx->state[3] += d;
    ctx->state[4] += e;
}

static void sha1_init(sha1_ctx *ctx)
{
    ctx->state[0] = 0x67452301u;
    ctx->state[1] = 0xEFCDAB89u;
    ctx->state[2] = 0x98BADCFEu;
    ctx->state[3] = 0x10325476u;
    ctx->state[4] = 0xC3D2E1F0u;
    ctx->bitcount = 0;
    ctx->buflen = 0;
}

static void sha1_update(sha1_ctx *ctx, const void *data, size_t len)
{
    const unsigned char *p = (const unsigned char *)data;

    ctx->bitcount += (uint32_t)(len * 8);
    while (len > 0) {
        size_t n = 64 - ctx->buflen;

        if (n > len)
            n = len;
        memcpy(ctx->buf + ctx->buflen, p, n);
        ctx->buflen += n;
        p += n;
        len -= n;

        if (ctx->buflen == 64) {
            sha1_block(ctx, ctx->buf);
            ctx->buflen = 0;
        }
    }
}

static void sha1_final(sha1_ctx *ctx, unsigned char out[20])
{
    uint64_t bits = (uint64_t)ctx->bitcount;
    unsigned char pad = 0x80;
    unsigned char zero = 0x00;
    unsigned char lenbuf[8];
    int i;

    sha1_update(ctx, &pad, 1);
    while (ctx->buflen != 56)
        sha1_update(ctx, &zero, 1);

    for (i = 0; i < 8; i++)
        lenbuf[i] = (unsigned char)((bits >> (8 * (7 - i))) & 0xff);
    sha1_update(ctx, lenbuf, 8);

    for (i = 0; i < 5; i++) {
        out[i * 4] = (unsigned char)((ctx->state[i] >> 24) & 0xff);
        out[i * 4 + 1] = (unsigned char)((ctx->state[i] >> 16) & 0xff);
        out[i * 4 + 2] = (unsigned char)((ctx->state[i] >> 8) & 0xff);
        out[i * 4 + 3] = (unsigned char)(ctx->state[i] & 0xff);
    }
}

static void base64_encode(const unsigned char *in, size_t len,
                          char *out, size_t outsz)
{
    static const char tbl[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t i, o = 0;

    for (i = 0; i + 2 < len; i += 3) {
        uint32_t v = ((uint32_t)in[i] << 16) |
                     ((uint32_t)in[i + 1] << 8) | in[i + 2];

        if (o + 4 >= outsz)
            break;
        out[o++] = tbl[(v >> 18) & 0x3f];
        out[o++] = tbl[(v >> 12) & 0x3f];
        out[o++] = tbl[(v >> 6) & 0x3f];
        out[o++] = tbl[v & 0x3f];
    }

    if (i < len && o + 4 < outsz) {
        uint32_t v = (uint32_t)in[i] << 16;

        if (i + 1 < len)
            v |= (uint32_t)in[i + 1] << 8;

        out[o++] = tbl[(v >> 18) & 0x3f];
        out[o++] = tbl[(v >> 12) & 0x3f];
        out[o++] = (i + 1 < len) ? tbl[(v >> 6) & 0x3f] : '=';
        out[o++] = '=';
    }
    out[o] = '\0';
}

static int ws_strncasecmp(const char *a, const char *b, size_t n)
{
    while (n > 0) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);

        if (ca != cb)
            return ca - cb;
        if (ca == 0)
            return 0;
        a++;
        b++;
        n--;
    }
    return 0;
}

static void ws_set_recv_timeout(int s, int seconds)
{
    struct timeval tv;

    tv.tv_sec = seconds;
    tv.tv_usec = 0;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
}

#ifdef WS_TLS
static int ws_tls_connect(xz_ws_t *ws, const char *host, int verify,
                          const char *ca_file, char *err, size_t errsz)
{
    long vr;

    OPENSSL_init_ssl(0, NULL);

    ws->ctx = SSL_CTX_new(TLS_client_method());
    if (ws->ctx == NULL) {
        snprintf(err, errsz, "SSL_CTX_new() failed");
        return -1;
    }

    if (verify) {
        SSL_CTX_set_verify(ws->ctx, SSL_VERIFY_PEER, NULL);
        if (ca_file != NULL && ca_file[0] != '\0') {
            if (SSL_CTX_load_verify_locations(ws->ctx, ca_file, NULL) != 1) {
                snprintf(err, errsz, "cannot load CA file: %s", ca_file);
                SSL_CTX_free(ws->ctx);
                ws->ctx = NULL;
                return -1;
            }
        } else {
            SSL_CTX_set_default_verify_paths(ws->ctx);
        }
    } else {
        SSL_CTX_set_verify(ws->ctx, SSL_VERIFY_NONE, NULL);
    }

    ws->ssl = SSL_new(ws->ctx);
    if (ws->ssl == NULL) {
        snprintf(err, errsz, "SSL_new() failed");
        SSL_CTX_free(ws->ctx);
        ws->ctx = NULL;
        return -1;
    }

    SSL_set_tlsext_host_name(ws->ssl, host);
    if (verify)
        SSL_set1_host(ws->ssl, host);
    SSL_set_fd(ws->ssl, ws->sock);

    if (SSL_connect(ws->ssl) != 1) {
        unsigned long e = ERR_get_error();
        char detail[256];

        if (e != 0)
            ERR_error_string_n(e, detail, sizeof(detail));
        else
            snprintf(detail, sizeof(detail), "unknown error");

        vr = SSL_get_verify_result(ws->ssl);
        if (vr != X509_V_OK)
            snprintf(err, errsz, "TLS handshake failed: %s",
                     X509_verify_cert_error_string(vr));
        else
            snprintf(err, errsz, "TLS handshake failed: %s", detail);

        SSL_free(ws->ssl);
        SSL_CTX_free(ws->ctx);
        ws->ssl = NULL;
        ws->ctx = NULL;
        return -1;
    }

    if (verify) {
        vr = SSL_get_verify_result(ws->ssl);
        if (vr != X509_V_OK) {
            snprintf(err, errsz, "certificate verification failed: %s",
                     X509_verify_cert_error_string(vr));
            SSL_free(ws->ssl);
            SSL_CTX_free(ws->ctx);
            ws->ssl = NULL;
            ws->ctx = NULL;
            return -1;
        }
    }
    return 0;
}
#endif

static void ws_tls_close(xz_ws_t *ws)
{
#ifdef WS_TLS
    if (ws->ssl != NULL) {
        if (ws->stop_requested)
            SSL_set_shutdown(ws->ssl, SSL_RECEIVED_SHUTDOWN | SSL_SENT_SHUTDOWN);
        SSL_shutdown(ws->ssl);
        SSL_free(ws->ssl);
        ws->ssl = NULL;
    }
    if (ws->ctx != NULL) {
        SSL_CTX_free(ws->ctx);
        ws->ctx = NULL;
    }
#else
    (void)ws;
#endif
}

static int ws_send_bytes(xz_ws_t *ws, const void *buf, size_t len)
{
    const char *p = (const char *)buf;

    while (len > 0) {
        int n;

#ifdef WS_TLS
        if (ws->ssl != NULL) {
            n = SSL_write(ws->ssl, p, (int)len);
            if (n <= 0) {
                int e = SSL_get_error(ws->ssl, n);

                if (e == SSL_ERROR_WANT_READ || e == SSL_ERROR_WANT_WRITE)
                    continue;
                return -1;
            }
        } else
#endif
        {
            n = (int)send(ws->sock, p, len, MSG_NOSIGNAL);
            if (n <= 0)
                return -1;
        }

        p += n;
        len -= (size_t)n;
    }
    return 0;
}

static int ws_recv_exact(xz_ws_t *ws, void *buf, size_t len)
{
    char *p = (char *)buf;

    while (len > 0) {
        int n;

#ifdef WS_TLS
        if (ws->ssl != NULL) {
            n = SSL_read(ws->ssl, p, (int)len);
            if (n <= 0) {
                int e = SSL_get_error(ws->ssl, n);

                if (e == SSL_ERROR_ZERO_RETURN)
                    return 0;
                if (e == SSL_ERROR_WANT_READ || e == SSL_ERROR_WANT_WRITE)
                    continue;
                if (e == SSL_ERROR_SYSCALL &&
                    (errno == EAGAIN || errno == EWOULDBLOCK))
                    return XZ_WS_RECV_TIMEOUT;
                return -1;
            }
        } else
#endif
        {
            n = (int)recv(ws->sock, p, len, 0);
            if (n == 0)
                return 0;
            if (n < 0) {
                if (errno == EAGAIN || errno == EWOULDBLOCK)
                    return XZ_WS_RECV_TIMEOUT;
                return -1;
            }
        }

        p += n;
        len -= (size_t)n;
    }
    return 1;
}

static const char *socket_error_text(long code)
{
    switch (code) {
    case ECONNREFUSED: return "connection refused";
    case EHOSTUNREACH: return "host unreachable";
    case ENETUNREACH:  return "network unreachable";
    case ETIMEDOUT:    return "timed out";
    default:           return "connect failed";
    }
}

static int tcp_connect(const char *host, const char *port,
                       char *err, size_t errsz)
{
    struct addrinfo hints;
    struct addrinfo *res = NULL;
    struct addrinfo *p;
    long saved_err = 0;
    int tried = 0;
    int rc;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    rc = getaddrinfo(host, port, &hints, &res);
    if (rc != 0) {
        snprintf(err, errsz, "DNS lookup failed: %s", host);
        return -1;
    }

    for (p = res; p != NULL; p = p->ai_next) {
        int s = socket(p->ai_family, p->ai_socktype, p->ai_protocol);

        if (s < 0)
            continue;

        tried++;
        if (connect(s, p->ai_addr, (socklen_t)p->ai_addrlen) == 0) {
            freeaddrinfo(res);
            return s;
        }

        saved_err = (long)errno;
        close(s);
    }
    freeaddrinfo(res);

    if (tried == 0)
        snprintf(err, errsz, "no usable address for %s", host);
    else
        snprintf(err, errsz, "connect %s:%s failed: %s (%ld)",
                 host, port, socket_error_text(saved_err), saved_err);
    return -1;
}

static int header_get(const char *resp, const char *name,
                      char *out, size_t outsz)
{
    const char *p = resp;
    size_t namelen = strlen(name);

    while ((p = strchr(p, '\n')) != NULL) {
        p++;
        if (ws_strncasecmp(p, name, namelen) == 0 && p[namelen] == ':') {
            size_t i = 0;

            p += namelen + 1;
            while (*p == ' ' || *p == '\t')
                p++;
            while (*p != '\r' && *p != '\n' && *p != '\0' && i + 1 < outsz)
                out[i++] = *p++;
            out[i] = '\0';
            return 1;
        }
    }
    return 0;
}

static void appendf(char *buf, size_t cap, const char *fmt, ...)
{
    size_t len = strlen(buf);
    va_list ap;

    if (len + 1 >= cap)
        return;
    va_start(ap, fmt);
    vsnprintf(buf + len, cap - len, fmt, ap);
    va_end(ap);
}

static int ws_handshake(xz_ws_t *ws, const char *host, const char *path,
                        const char *token, const char *device_id,
                        const char *client_id, const char *origin,
                        char *err, size_t errsz)
{
    unsigned char key_raw[16];
    char key_b64[32];
    char accept_expected[64];
    char accept_got[128];
    char extra[1024];
    char req[3200];
    char resp[4096];
    unsigned char digest[20];
    sha1_ctx sha;
    size_t n = 0;
    int i;

    for (i = 0; i < 16; i++)
        key_raw[i] = (unsigned char)(rand() & 0xff);
    base64_encode(key_raw, sizeof(key_raw), key_b64, sizeof(key_b64));

    extra[0] = '\0';
    if (token != NULL && token[0] != '\0')
        appendf(extra, sizeof(extra), "Authorization: Bearer %s\r\n", token);
    appendf(extra, sizeof(extra), "Protocol-Version: %d\r\n",
            XZ_WS_PROTOCOL_VERSION);
    if (device_id != NULL && device_id[0] != '\0')
        appendf(extra, sizeof(extra), "Device-Id: %s\r\n", device_id);
    if (client_id != NULL && client_id[0] != '\0')
        appendf(extra, sizeof(extra), "Client-Id: %s\r\n", client_id);
    appendf(extra, sizeof(extra), "Sec-WebSocket-Protocol: %s\r\n",
            XZ_WS_SUBPROTOCOL);
    if (origin != NULL && origin[0] != '\0')
        appendf(extra, sizeof(extra), "Origin: %s\r\n", origin);

    snprintf(req, sizeof(req),
             "GET %s HTTP/1.1\r\n"
             "Host: %s\r\n"
             "%s"
             "Upgrade: websocket\r\n"
             "Connection: Upgrade\r\n"
             "Sec-WebSocket-Key: %s\r\n"
             "Sec-WebSocket-Version: 13\r\n"
             "User-Agent: %s\r\n"
             "\r\n",
             path, host, extra, key_b64, XZ_WS_USER_AGENT);

    if (ws->verbose)
        printf("[ws] handshake request:\n%s", req);

    if (ws_send_bytes(ws, req, strlen(req)) != 0) {
        snprintf(err, errsz, "send handshake failed");
        return -1;
    }

    while (n + 1 < sizeof(resp)) {
        char c;

        if (ws_recv_exact(ws, &c, 1) != 1) {
            snprintf(err, errsz, "handshake response timeout");
            return -1;
        }
        resp[n++] = c;
        if (n >= 4 && memcmp(resp + n - 4, "\r\n\r\n", 4) == 0)
            break;
    }
    resp[n] = '\0';

    if (ws->verbose)
        printf("[ws] handshake response:\n%s", resp);

    if (strncmp(resp, "HTTP/1.1 101", 12) != 0) {
        snprintf(err, errsz, "handshake failed: %.40s", resp);
        return -1;
    }

    if (!header_get(resp, "Sec-WebSocket-Accept", accept_got, sizeof(accept_got))) {
        snprintf(err, errsz, "missing Sec-WebSocket-Accept");
        return -1;
    }

    sha1_init(&sha);
    sha1_update(&sha, key_b64, strlen(key_b64));
    sha1_update(&sha, "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", 36);
    sha1_final(&sha, digest);
    base64_encode(digest, sizeof(digest), accept_expected, sizeof(accept_expected));

    if (strcmp(accept_expected, accept_got) != 0) {
        snprintf(err, errsz, "Sec-WebSocket-Accept mismatch");
        return -1;
    }
    return 0;
}

static int ws_send_frame_locked(xz_ws_t *ws, int opcode,
                                const void *data, size_t len)
{
    unsigned char hdr[16];
    unsigned char mask[4];
    unsigned char stack_payload[512];
    unsigned char *payload;
    size_t hlen = 0;
    size_t i;
    int rc;

    hdr[hlen++] = (unsigned char)(0x80 | (opcode & 0x0f));
    if (len < 126) {
        hdr[hlen++] = (unsigned char)(0x80 | len);
    } else if (len <= 0xffff) {
        hdr[hlen++] = (unsigned char)(0x80 | 126);
        hdr[hlen++] = (unsigned char)((len >> 8) & 0xff);
        hdr[hlen++] = (unsigned char)(len & 0xff);
    } else {
        int k;

        hdr[hlen++] = (unsigned char)(0x80 | 127);
        for (k = 0; k < 8; k++)
            hdr[hlen++] = (unsigned char)(((uint64_t)len >> (8 * (7 - k))) & 0xff);
    }

    for (i = 0; i < 4; i++)
        mask[i] = (unsigned char)(rand() & 0xff);
    memcpy(hdr + hlen, mask, 4);
    hlen += 4;

    if (len <= sizeof(stack_payload)) {
        payload = stack_payload;
    } else {
        payload = (unsigned char *)malloc(len);
        if (payload == NULL)
            return -1;
    }
    for (i = 0; i < len; i++)
        payload[i] = ((const unsigned char *)data)[i] ^ mask[i % 4];

    rc = ws_send_bytes(ws, hdr, hlen);
    if (rc == 0)
        rc = ws_send_bytes(ws, payload, len);
    if (payload != stack_payload)
        free(payload);

    if (ws->verbose)
        printf("[ws] send opcode=0x%x len=%lu\n",
               opcode, (unsigned long)len);
    return rc;
}

static int ws_send_frame(xz_ws_t *ws, int opcode, const void *data, size_t len)
{
    int rc;

    pthread_mutex_lock(&ws->send_lock);
    rc = ws_send_frame_locked(ws, opcode, data, len);
    pthread_mutex_unlock(&ws->send_lock);
    return rc;
}

static int ws_read_frame(xz_ws_t *ws, int *opcode, unsigned char **payload,
                         size_t *plen, int *fin)
{
    unsigned char b0, b1;
    unsigned char mask[4] = {0, 0, 0, 0};
    uint64_t len;
    unsigned char *buf;
    size_t i;
    int r;

    r = ws_recv_exact(ws, &b0, 1);
    if (r != 1)
        return r;

    r = ws_recv_exact(ws, &b1, 1);
    if (r != 1)
        return -1;

    *fin = (b0 & 0x80) != 0;
    *opcode = b0 & 0x0f;
    len = b1 & 0x7f;

    if (len == 126) {
        unsigned char e[2];

        if (ws_recv_exact(ws, e, 2) != 1)
            return -1;
        len = ((uint64_t)e[0] << 8) | e[1];
    } else if (len == 127) {
        unsigned char e[8];
        int k;

        if (ws_recv_exact(ws, e, 8) != 1)
            return -1;
        len = 0;
        for (k = 0; k < 8; k++)
            len = (len << 8) | e[k];
    }

    if (len > XZ_WS_MAX_PAYLOAD) {
        fprintf(stderr, "[ws] frame too large: %lu\n", (unsigned long)len);
        return -1;
    }

    if (b1 & 0x80) {
        if (ws_recv_exact(ws, mask, 4) != 1)
            return -1;
    }

    buf = (unsigned char *)malloc((size_t)len + 1);
    if (buf == NULL)
        return -1;

    if (len > 0 && ws_recv_exact(ws, buf, (size_t)len) != 1) {
        free(buf);
        return -1;
    }
    buf[len] = '\0';

    if (b1 & 0x80) {
        for (i = 0; i < len; i++)
            buf[i] ^= mask[i % 4];
    }

    *payload = buf;
    *plen = (size_t)len;

    if (ws->verbose)
        printf("[ws] recv opcode=0x%x len=%lu fin=%d\n",
               *opcode, (unsigned long)len, *fin);
    return 1;
}

static int ws_read_message(xz_ws_t *ws, int *opcode,
                           unsigned char **out, size_t *outlen)
{
    unsigned char *acc = NULL;
    size_t acc_len = 0;
    int msg_op = -1;

    for (;;) {
        unsigned char *p = NULL;
        size_t len = 0;
        int op = 0;
        int fin = 0;
        int rc = ws_read_frame(ws, &op, &p, &len, &fin);

        if (rc <= 0) {
            free(acc);
            return rc;
        }

        if (op == 0x9) {
            ws_send_frame(ws, 0xA, p, len);
            free(p);
            continue;
        }
        if (op == 0xA) {
            free(p);
            continue;
        }
        if (op == 0x8) {
            unsigned int code = 0;
            char reason[124];

            reason[0] = '\0';
            if (len >= 2) {
                size_t rlen = len - 2;

                code = ((unsigned int)p[0] << 8) | p[1];
                if (rlen > sizeof(reason) - 1)
                    rlen = sizeof(reason) - 1;
                memcpy(reason, p + 2, rlen);
                reason[rlen] = '\0';
            }
            if (ws->verbose)
                printf("[ws] close frame code=%u reason=%s\n", code, reason);

            ws->close_sent = 1;
            ws_send_frame(ws, 0x8, p, len);
            free(p);
            free(acc);
            return 0;
        }

        if (msg_op == -1)
            msg_op = op;

        acc = (unsigned char *)realloc(acc, acc_len + len + 1);
        if (acc == NULL) {
            free(p);
            return -1;
        }
        memcpy(acc + acc_len, p, len);
        acc_len += len;
        acc[acc_len] = '\0';
        free(p);

        if (fin) {
            *opcode = msg_op;
            *out = acc;
            *outlen = acc_len;
            return 1;
        }
    }
}

static int parse_url(const char *url, xz_url_t *u)
{
    const char *p;
    const char *slash;
    size_t n;

    memset(u, 0, sizeof(*u));

    if (strncmp(url, "ws://", 5) == 0) {
        p = url + 5;
        u->tls = 0;
    } else if (strncmp(url, "wss://", 6) == 0) {
        p = url + 6;
        u->tls = 1;
    } else {
        return -1;
    }

    slash = strchr(p, '/');
    if (slash == NULL) {
        n = strlen(p);
        snprintf(u->path, sizeof(u->path), "/");
    } else {
        n = (size_t)(slash - p);
        snprintf(u->path, sizeof(u->path), "%s", slash);
    }

    if (n >= sizeof(u->host))
        n = sizeof(u->host) - 1;
    memcpy(u->host, p, n);
    u->host[n] = '\0';

    p = strchr(u->host, ':');
    if (p != NULL) {
        snprintf(u->port, sizeof(u->port), "%s", p + 1);
        u->host[p - u->host] = '\0';
    } else {
        snprintf(u->port, sizeof(u->port), "%s", u->tls ? "443" : "80");
    }
    return u->host[0] ? 0 : -1;
}

static void ws_destroy(xz_ws_t *ws)
{
    if (ws == NULL)
        return;
    ws_tls_close(ws);
    if (ws->sock >= 0)
        close(ws->sock);
    pthread_mutex_destroy(&ws->send_lock);
    free(ws);
}

xz_ws_t *xz_ws_connect(const char *url, const char *token,
                       const char *device_id, const char *client_id,
                       int insecure, const char *ca_file, int verbose,
                       char *err, size_t errsz)
{
    xz_url_t u;
    xz_ws_t *ws;

    if (err != NULL && errsz > 0)
        err[0] = '\0';
    if (url == NULL || parse_url(url, &u) != 0) {
        if (err != NULL)
            snprintf(err, errsz, "URL must start with ws:// or wss://");
        return NULL;
    }

#ifndef WS_TLS
    if (u.tls) {
        if (err != NULL)
            snprintf(err, errsz, "TLS support is not compiled in (WS_TLS)");
        return NULL;
    }
#endif

    ws = (xz_ws_t *)calloc(1, sizeof(*ws));
    if (ws == NULL) {
        if (err != NULL)
            snprintf(err, errsz, "out of memory");
        return NULL;
    }
    ws->sock = -1;
    ws->tls = u.tls;
    ws->verbose = verbose;
    if (pthread_mutex_init(&ws->send_lock, NULL) != 0) {
        if (err != NULL)
            snprintf(err, errsz, "mutex init failed");
        free(ws);
        return NULL;
    }

    srand((unsigned)time(NULL) ^ (unsigned)getpid());

    ws->sock = tcp_connect(u.host, u.port, err, errsz);
    if (ws->sock < 0) {
        ws_destroy(ws);
        return NULL;
    }
    ws_set_recv_timeout(ws->sock, XZ_WS_RECV_TIMEOUT_SEC);

#ifdef WS_TLS
    if (u.tls) {
        if (ws_tls_connect(ws, u.host, !insecure, ca_file, err, errsz) != 0) {
            ws_destroy(ws);
            return NULL;
        }
    }
#else
    (void)insecure;
    (void)ca_file;
#endif

    if (ws_handshake(ws, u.host, u.path, token, device_id, client_id,
                     u.host, err, errsz) != 0) {
        ws_destroy(ws);
        return NULL;
    }
    return ws;
}

int xz_ws_send_text(xz_ws_t *ws, const char *text)
{
    if (ws == NULL || text == NULL)
        return -1;
    return ws_send_frame(ws, 0x1, text, strlen(text));
}

int xz_ws_send_binary(xz_ws_t *ws, const void *data, size_t len)
{
    if (ws == NULL || data == NULL)
        return -1;
    return ws_send_frame(ws, 0x2, data, len);
}

int xz_ws_recv(xz_ws_t *ws, int *opcode, unsigned char **data, size_t *len)
{
    if (ws == NULL || opcode == NULL || data == NULL || len == NULL)
        return -1;
    *data = NULL;
    *len = 0;
    return ws_read_message(ws, opcode, data, len);
}

void xz_ws_request_stop(xz_ws_t *ws)
{
    if (ws == NULL)
        return;
    ws->stop_requested = 1;
    if (ws->sock >= 0)
        shutdown(ws->sock, SHUT_RDWR);
}

void xz_ws_close(xz_ws_t *ws)
{
    if (ws == NULL)
        return;
    if (ws->sock >= 0 && !ws->stop_requested && !ws->close_sent) {
        if (ws_send_frame(ws, 0x8, NULL, 0) == 0)
            ws->close_sent = 1;
    }
    ws_destroy(ws);
}
