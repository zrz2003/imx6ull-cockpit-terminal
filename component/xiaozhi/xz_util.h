/* Environment and device-identity helpers. */
#ifndef XZ_UTIL_H
#define XZ_UTIL_H

#include <stddef.h>

const char *xz_default_ca(void);
void xz_mac_to_uuid(const char *mac, char *out, size_t outsz);

const char *xz_env_str(const char *name, const char *def);
int xz_env_bool(const char *name, int def);
int xz_env_int(const char *name, int def);
int xz_env_port(const char *name, int def);

#endif /* XZ_UTIL_H */
