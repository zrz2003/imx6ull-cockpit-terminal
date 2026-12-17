/* MCP JSON-RPC handling. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "xz_device.h"
#include "xz_json.h"
#include "xz_mcp.h"

static void send_json(xz_ws_t *ws, const char *json)
{
    xz_ws_send_text(ws, json);
}

static void send_rpc_error(xz_ws_t *ws, const char *id, const char *session,
                           int code, const char *message)
{
    char reply[768];

    snprintf(reply, sizeof(reply),
             "{\"type\":\"mcp\",\"payload\":{\"jsonrpc\":\"2.0\",\"id\":%s,"
             "\"error\":{\"code\":%d,\"message\":\"%s\"}},"
             "\"session_id\":\"%s\"}",
             id[0] ? id : "1", code, message, session);
    send_json(ws, reply);
}

static void send_tool_result(xz_ws_t *ws, const char *id, const char *session,
                             const char *text, int is_error)
{
    char reply[768];

    snprintf(reply, sizeof(reply),
             "{\"type\":\"mcp\",\"payload\":{\"jsonrpc\":\"2.0\",\"id\":%s,"
             "\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"%s\"}],"
             "\"isError\":%s}},"
             "\"session_id\":\"%s\"}",
             id[0] ? id : "1", text, is_error ? "true" : "false", session);
    send_json(ws, reply);
}

void xz_mcp_handle(xz_ws_t *ws, const char *json, const char *session_id)
{
    char method[64] = "";
    char id[32] = "";
    char session[128] = "";
    char reply[1536];

    if (ws == NULL || json == NULL)
        return;

    xz_json_get_string(json, "method", method, sizeof(method));
    xz_json_get_string(json, "id", id, sizeof(id));
    xz_json_get_string(json, "session_id", session, sizeof(session));
    if (session[0] == '\0' && session_id != NULL)
        snprintf(session, sizeof(session), "%s", session_id);

    if (strcmp(method, "initialize") == 0) {
        snprintf(reply, sizeof(reply),
                 "{\"type\":\"mcp\",\"payload\":{\"jsonrpc\":\"2.0\",\"id\":%s,"
                 "\"result\":{\"protocolVersion\":\"2024-11-05\","
                 "\"capabilities\":{},"
                 "\"serverInfo\":{\"name\":\"control_center\",\"version\":\"1.0.0\"}}},"
                 "\"session_id\":\"%s\"}",
                 id[0] ? id : "1", session);
        send_json(ws, reply);

        snprintf(reply, sizeof(reply),
                 "{\"type\":\"mcp\",\"payload\":{\"jsonrpc\":\"2.0\","
                 "\"method\":\"notifications/initialized\"},"
                 "\"session_id\":\"%s\"}", session);
        send_json(ws, reply);
        printf("[mcp] initialize\n");
    } else if (strcmp(method, "tools/list") == 0) {
        snprintf(reply, sizeof(reply),
                 "{\"type\":\"mcp\",\"payload\":{\"jsonrpc\":\"2.0\",\"id\":%s,"
                 "\"result\":{\"tools\":[{"
                 "\"name\":\"set_light\","
                 "\"description\":\"打开或关闭板子上的 LED。用户说开灯/关灯时调用。\","
                 "\"inputSchema\":{\"type\":\"object\",\"properties\":{"
                 "\"on\":{\"type\":\"boolean\",\"description\":\"true=开灯，false=关灯\"},"
                 "\"led\":{\"type\":\"integer\",\"minimum\":0,\"maximum\":1,"
                 "\"description\":\"0=led0（gpio131），1=led1（gpio132），默认0\"}},"
                 "\"required\":[\"on\"]}}]}},"
                 "\"session_id\":\"%s\"}",
                 id[0] ? id : "1", session);
        send_json(ws, reply);
        printf("[mcp] tools/list\n");
    } else if (strcmp(method, "tools/call") == 0) {
        int on = -1;
        int led = 0;
        char name[64] = "";
        char on_s[16] = "";
        char led_s[16] = "";
        const char *text;
        int is_error = 0;

        xz_json_get_string(json, "name", name, sizeof(name));
        if (strcmp(name, "set_light") != 0) {
            send_rpc_error(ws, id, session, -32602, "Unknown tool");
            printf("[mcp] tools/call unknown tool: %s\n", name);
            return;
        }

        if (xz_json_get_string(json, "on", on_s, sizeof(on_s)) == 0) {
            if (strcmp(on_s, "true") == 0)
                on = 1;
            else if (strcmp(on_s, "false") == 0)
                on = 0;
        }
        if (on < 0) {
            if (strstr(json, "开灯") != NULL)
                on = 1;
            else if (strstr(json, "关灯") != NULL)
                on = 0;
        }

        if (xz_json_get_string(json, "led", led_s, sizeof(led_s)) == 0)
            led = atoi(led_s);
        if (led < 0 || led > 1)
            led = 0;

        if (on < 0) {
            text = "没有识别到 on 参数";
            is_error = 1;
        } else if (xz_light_set(led, on) == 0) {
            text = on ? "灯已打开" : "灯已关闭";
        } else {
            text = "控制灯失败（没有 /dev/100ask_led）";
            is_error = 1;
        }

        send_tool_result(ws, id, session, text, is_error);
        printf("[mcp] tools/call set_light -> %s\n", text);
    } else {
        if (id[0] != '\0')
            send_rpc_error(ws, id, session, -32601, "Method not found");
        printf("[mcp] unknown method: %s\n", method);
    }
}
