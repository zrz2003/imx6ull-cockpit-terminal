/* Minimal JSON string extraction. */
#ifndef XZ_JSON_H
#define XZ_JSON_H

#include <stddef.h>

int xz_json_get_string(const char *json, const char *key,
                       char *out, size_t outsz);
int xz_json_get_object_string(const char *json, const char *obj,
                              const char *key, char *out, size_t outsz);

#endif /* XZ_JSON_H */
