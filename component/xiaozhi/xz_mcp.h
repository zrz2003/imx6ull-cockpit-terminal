/* MCP JSON-RPC handling. */
#ifndef XZ_MCP_H
#define XZ_MCP_H

#include "xz_ws.h"

void xz_mcp_handle(xz_ws_t *ws, const char *json, const char *session_id);

#endif /* XZ_MCP_H */
