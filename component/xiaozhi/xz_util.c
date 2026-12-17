/* Environment and device-identity helpers. */
#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "xz_util.h"

const char *xz_default_ca(void)
{
    static const char *candidates[] = {
        "/etc/ssl/certs/ca-certificates.crt",
        "/etc/pki/tls/certs/ca-bundle.crt",
        "/etc/ssl/cert.pem",
        "/mnt/ca-certificates.crt",
        NULL
    };
    const char *env = getenv("XZ_CA");
    int i;

    if (env != NULL && env[0] != '\0')
        return env;

    for (i = 0; candidates[i] != NULL; i++) {
        if (access(candidates[i], R_OK) == 0)
            return candidates[i];
    }
    return NULL;
}

void xz_mac_to_uuid(const char *mac, char *out, size_t outsz)
{
    char hex[16];
    int n = 0;

    for (; mac != NULL && *mac && n < 12; mac++) {
        if (isxdigit((unsigned char)*mac))
            hex[n++] = (char)tolower((unsigned char)*mac);
    }
    hex[n] = '\0';

    if (n != 12) {
        snprintf(out, outsz, "00000000-0000-4000-8000-000000000000");
        return;
    }

    snprintf(out, outsz, "%.8s-%.4s-4%.3s-8%.3s-%s",
             hex, hex + 8, hex + 4, hex, hex);
}

const char *xz_env_str(const char *name, const char *def)
{
    const char *v = getenv(name);

    return (v != NULL && v[0] != '\0') ? v : def;
}

int xz_env_bool(const char *name, int def)
{
    const char *v = getenv(name);

    if (v == NULL || v[0] == '\0')
        return def;
    return v[0] == '1' ? 1 : 0;
}

int xz_env_int(const char *name, int def)
{
    const char *v = getenv(name);

    if (v == NULL || v[0] == '\0')
        return def;
    return atoi(v);
}

int xz_env_port(const char *name, int def)
{
    const char *v = getenv(name);
    int p;

    if (v == NULL || v[0] == '\0')
        return def;
    p = atoi(v);
    return (p > 0 && p < 65536) ? p : def;
}
