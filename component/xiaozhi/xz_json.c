/* Minimal JSON string extraction. */
#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "xz_json.h"

static const char *skip_ws(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
        p++;
    return p;
}

int xz_json_get_string(const char *json, const char *key,
                       char *out, size_t outsz)
{
    char pat[64];
    const char *p;
    size_t i = 0;

    if (out == NULL || outsz == 0)
        return -1;
    out[0] = '\0';
    if (json == NULL || key == NULL)
        return -1;

    snprintf(pat, sizeof(pat), "\"%s\"", key);
    p = strstr(json, pat);
    if (p == NULL)
        return -1;
    p = skip_ws(p + strlen(pat));
    if (*p != ':')
        return -1;
    p = skip_ws(p + 1);

    if (*p == '"') {
        p++;
        while (*p && *p != '"' && i + 1 < outsz) {
            if (*p == '\\' && p[1]) {
                p++;
                switch (*p) {
                case 'n': out[i++] = '\n'; break;
                case 'r': out[i++] = '\r'; break;
                case 't': out[i++] = '\t'; break;
                default:  out[i++] = *p; break;
                }
                p++;
            } else {
                out[i++] = *p++;
            }
        }
    } else {
        while (*p && *p != ',' && *p != '}' && *p != ']' &&
               !isspace((unsigned char)*p) && i + 1 < outsz)
            out[i++] = *p++;
    }
    out[i] = '\0';
    return 0;
}

int xz_json_get_object_string(const char *json, const char *obj,
                              const char *key, char *out, size_t outsz)
{
    char pat[64];
    char tmp[1024];
    const char *start;
    const char *end;
    size_t n;

    if (out != NULL && outsz > 0)
        out[0] = '\0';
    if (json == NULL || obj == NULL)
        return -1;

    snprintf(pat, sizeof(pat), "\"%s\"", obj);
    start = strstr(json, pat);
    if (start == NULL)
        return -1;
    start = strchr(start, '{');
    if (start == NULL)
        return -1;
    start++;
    end = strchr(start, '}');
    if (end == NULL)
        return -1;

    n = (size_t)(end - start);
    if (n >= sizeof(tmp))
        n = sizeof(tmp) - 1;
    memcpy(tmp, start, n);
    tmp[n] = '\0';

    return xz_json_get_string(tmp, key, out, outsz);
}
