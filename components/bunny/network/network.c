#include "network.h"
#include "wifi.h"
#include "../config/config.h"
#include "../include/bunny.h"
#include "../protocol/protocol.h"

#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_err.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"

#include <ctype.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char* TAG = "bunny_network";
static const char* BCP_PROTOCOL_VERSION = "0.1.0";

static httpd_handle_t s_server = NULL;
static bool s_ws_connected = false;
static char s_ws_path[64] = "/bunny";
static int s_active_client_fd = -1;
static bool s_app_handshake_ok = false;
static char s_active_engine_id[64] = "";

static portMUX_TYPE s_session_mux = portMUX_INITIALIZER_UNLOCKED;
static int64_t s_last_activity_time = 0;
static uint32_t s_session_timeout_ms = 15000;
static esp_timer_handle_t s_inactivity_timer = NULL;

static void reset_active_session(const char* reason)
{
    if (reason) {
        ESP_LOGW(TAG, "Resetting active session: %s", reason);
    }
    portENTER_CRITICAL(&s_session_mux);
    s_ws_connected = false;
    s_app_handshake_ok = false;
    s_active_client_fd = -1;
    s_active_engine_id[0] = '\0';
    s_last_activity_time = 0;
    portEXIT_CRITICAL(&s_session_mux);
}

static void mark_activity(void)
{
    portENTER_CRITICAL(&s_session_mux);
    s_last_activity_time = esp_timer_get_time();
    portEXIT_CRITICAL(&s_session_mux);
}

static void ws_session_close_fn(httpd_handle_t hd, int sockfd)
{
    bool was_active = false;
    portENTER_CRITICAL(&s_session_mux);
    if (sockfd == s_active_client_fd) {
        s_ws_connected = false;
        s_app_handshake_ok = false;
        s_active_client_fd = -1;
        s_active_engine_id[0] = '\0';
        s_last_activity_time = 0;
        was_active = true;
    }
    portEXIT_CRITICAL(&s_session_mux);

    if (was_active) {
        ESP_LOGW(TAG, "Active WebSocket session closed via close_fn (sockfd=%d)", sockfd);
    }
    close(sockfd);
}

static void session_inactivity_timer_cb(void* arg)
{
    int active_fd = -1;
    int64_t last_time = 0;
    uint32_t timeout_ms = 0;

    portENTER_CRITICAL(&s_session_mux);
    active_fd = s_active_client_fd;
    last_time = s_last_activity_time;
    timeout_ms = s_session_timeout_ms;
    portEXIT_CRITICAL(&s_session_mux);

    if (active_fd >= 0 && last_time > 0 && timeout_ms > 0) {
        int64_t now = esp_timer_get_time();
        int64_t elapsed_ms = (now - last_time) / 1000;
        if (elapsed_ms > timeout_ms) {
            ESP_LOGW(TAG, "Session inactivity timeout (%lld ms > %u ms). Triggering close on fd=%d",
                     (long long)elapsed_ms, (unsigned)timeout_ms, active_fd);
            if (s_server) {
                httpd_sess_trigger_close(s_server, active_fd);
            }
            reset_active_session("inactivity timeout");
        }
    }
}

static const char* skip_ws(const char* p)
{
    while (p && *p && isspace((unsigned char)*p)) {
        ++p;
    }
    return p;
}

static bool json_extract_string(const char* json, const char* key, char* out, size_t out_len)
{
    if (!json || !key || !out || out_len == 0) {
        return false;
    }

    char pattern[64];
    int n = snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    if (n <= 0 || (size_t)n >= sizeof(pattern)) {
        return false;
    }

    const char* p = strstr(json, pattern);
    if (!p) {
        return false;
    }
    p += strlen(pattern);
    p = skip_ws(p);
    if (!p || *p != ':') {
        return false;
    }
    p++;
    p = skip_ws(p);
    if (!p || *p != '"') {
        return false;
    }
    p++;

    size_t i = 0;
    while (*p && *p != '"' && i + 1 < out_len) {
        if (*p == '\\' && *(p + 1) != '\0') {
            ++p;
        }
        out[i++] = *p++;
    }
    out[i] = '\0';
    return (*p == '"' && i > 0);
}

static bool json_has_object_key(const char* json, const char* key)
{
    if (!json || !key) {
        return false;
    }

    char pattern[64];
    int n = snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    if (n <= 0 || (size_t)n >= sizeof(pattern)) {
        return false;
    }

    const char* p = strstr(json, pattern);
    if (!p) {
        return false;
    }
    p += strlen(pattern);
    p = skip_ws(p);
    if (!p || *p != ':') {
        return false;
    }
    p++;
    p = skip_ws(p);
    return (p && *p == '{');
}

static bool constant_time_compare(const char* a, const char* b)
{
    if (!a || !b) {
        return false;
    }
    size_t len_a = strlen(a);
    size_t len_b = strlen(b);
    size_t max_len = len_a > len_b ? len_a : len_b;
    unsigned char result = (unsigned char)(len_a ^ len_b);

    for (size_t i = 0; i < max_len; i++) {
        unsigned char char_a = (i < len_a) ? (unsigned char)a[i] : 0;
        unsigned char char_b = (i < len_b) ? (unsigned char)b[i] : 0;
        result |= (char_a ^ char_b);
    }

    return result == 0;
}

static esp_err_t ws_send_text(httpd_req_t* req, const char* text)
{
    httpd_ws_frame_t frame = {
        .final = true,
        .fragmented = false,
        .type = HTTPD_WS_TYPE_TEXT,
        .payload = (uint8_t*)text,
        .len = strlen(text),
    };
    return httpd_ws_send_frame(req, &frame);
}

bool bunny_network_send_text(const char* text)
{
    int client_fd = -1;
    bool handshake_ok = false;
    httpd_handle_t server = NULL;

    portENTER_CRITICAL(&s_session_mux);
    server = s_server;
    client_fd = s_active_client_fd;
    handshake_ok = s_app_handshake_ok;
    portEXIT_CRITICAL(&s_session_mux);

    if (!text || !server || client_fd < 0 || !handshake_ok) {
        return false;
    }

    httpd_ws_frame_t frame = {
        .final = true,
        .fragmented = false,
        .type = HTTPD_WS_TYPE_TEXT,
        .payload = (uint8_t*)text,
        .len = strlen(text),
    };

    esp_err_t ret = httpd_ws_send_frame_async(server, client_fd, &frame);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "WebSocket async send failed: %s", esp_err_to_name(ret));
        return false;
    }

    return true;
}

static esp_err_t ws_send_handshake_error(httpd_req_t* req,
                                         const char* error_code,
                                         const char* message)
{
    char payload[256];
    snprintf(payload, sizeof(payload),
             "{\"type\":\"handshake_error\",\"error_code\":\"%s\",\"message\":\"%s\"}",
             error_code ? error_code : "HANDSHAKE_ERROR",
             message ? message : "handshake failed");
    return ws_send_text(req, payload);
}

static esp_err_t ws_send_capabilities_manifest(httpd_req_t* req)
{
    const size_t cap_buf_len = 8192;
    char* capabilities_json = (char*)malloc(cap_buf_len);
    if (!capabilities_json) {
        ESP_LOGE(TAG, "No memory for capabilities buffer");
        return ESP_ERR_NO_MEM;
    }

    size_t cap_len = bunny_serialize_capabilities(capabilities_json, cap_buf_len);
    if (cap_len == 0) {
        ESP_LOGE(TAG, "Capabilities serialization failed");
        free(capabilities_json);
        return ESP_FAIL;
    }

    // Registry serialization truncates to len-1; detect near-capacity payloads as unsafe.
    if (cap_len >= cap_buf_len - 1) {
        ESP_LOGE(TAG, "Capabilities payload too large for current buffer");
        free(capabilities_json);
        return ESP_ERR_NO_MEM;
    }

    const bunny_config_t* cfg = bunny_config_get();
    const char* device_id = (cfg && cfg->device.id) ? cfg->device.id : "unknown";

    size_t payload_len = cap_len + 256;
    char* payload = (char*)malloc(payload_len);
    if (!payload) {
        ESP_LOGE(TAG, "No memory for capabilities manifest payload");
        free(capabilities_json);
        return ESP_ERR_NO_MEM;
    }

    int written = snprintf(payload, payload_len,
                           "{\"type\":\"capabilities_manifest\",\"status\":\"ok\",\"device_id\":\"%s\",\"protocol_version\":\"%s\",\"capabilities\":%s}",
                           device_id,
                           BCP_PROTOCOL_VERSION,
                           capabilities_json);
    if (written <= 0 || (size_t)written >= payload_len) {
        ESP_LOGE(TAG, "Capabilities payload too large");
        free(payload);
        free(capabilities_json);
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "Capabilities manifest payload: %s", payload);

    esp_err_t ret = ws_send_text(req, payload);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "Capabilities manifest sent (%u bytes)", (unsigned)cap_len);
    }

    free(payload);
    free(capabilities_json);
    return ret;
}

static esp_err_t ws_handle_app_handshake(httpd_req_t* req, const char* payload)
{
    char type[32] = {0};
    char engine_id[64] = {0};
    char protocol_version[32] = {0};

    if (!json_extract_string(payload, "type", type, sizeof(type))) {
        (void)ws_send_handshake_error(req, "MISSING_FIELDS", "missing type");
        return ESP_FAIL;
    }
    if (strcmp(type, "handshake_init") != 0) {
        (void)ws_send_handshake_error(req, "INVALID_TYPE", "expected handshake_init");
        return ESP_FAIL;
    }
    if (!json_extract_string(payload, "engine_id", engine_id, sizeof(engine_id)) ||
        !json_extract_string(payload, "protocol_version", protocol_version, sizeof(protocol_version)) ||
        !json_has_object_key(payload, "capabilities")) {
        (void)ws_send_handshake_error(req, "MISSING_FIELDS",
                                      "required fields: engine_id, protocol_version, capabilities");
        return ESP_FAIL;
    }
    if (strcmp(protocol_version, BCP_PROTOCOL_VERSION) != 0) {
        (void)ws_send_handshake_error(req, "PROTOCOL_MISMATCH", "unsupported protocol_version");
        return ESP_FAIL;
    }

    const bunny_config_t* cfg = bunny_config_get();
    const char* configured_token = (cfg && cfg->security.auth_token) ? cfg->security.auth_token : "";

    if (configured_token[0] == '\0') {
        ESP_LOGW(TAG, "AUTH DISABLED: security.auth_token is empty");
    } else {
        char received_token[128] = {0};
        bool has_token = json_extract_string(payload, "auth_token", received_token, sizeof(received_token));
        if (!has_token || !constant_time_compare(received_token, configured_token)) {
            ESP_LOGW(TAG, "Handshake auth failed: token mismatch or missing");
            (void)ws_send_handshake_error(req, "AUTH_FAILED", "authentication token invalid or missing");
            return ESP_FAIL;
        }
    }

    const char* device_id = (cfg && cfg->device.id) ? cfg->device.id : "unknown";

    char ack[256];
    snprintf(ack, sizeof(ack),
             "{\"type\":\"handshake_ack\",\"status\":\"ok\",\"device_id\":\"%s\",\"protocol_version\":\"%s\"}",
             device_id,
             BCP_PROTOCOL_VERSION);

    esp_err_t ret = ws_send_text(req, ack);
    if (ret != ESP_OK) {
        return ret;
    }

    portENTER_CRITICAL(&s_session_mux);
    s_app_handshake_ok = true;
    s_ws_connected = true;
    strncpy(s_active_engine_id, engine_id, sizeof(s_active_engine_id) - 1);
    s_active_engine_id[sizeof(s_active_engine_id) - 1] = '\0';
    s_last_activity_time = esp_timer_get_time();
    portEXIT_CRITICAL(&s_session_mux);
    ESP_LOGI(TAG, "BCP handshake accepted (engine_id=%s protocol_version=%s)",
             s_active_engine_id, BCP_PROTOCOL_VERSION);

    ret = ws_send_capabilities_manifest(req);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to send capabilities manifest after handshake");
        return ret;
    }

    return ESP_OK;
}

static esp_err_t ws_handle_post_handshake_text(httpd_req_t* req, const char* payload)
{
    char type[32] = {0};
    if (!json_extract_string(payload, "type", type, sizeof(type))) {
        ESP_LOGW(TAG, "Ignoring message without type after handshake");
        return ESP_OK;
    }

    if (strcmp(type, "heartbeat") == 0 || strcmp(type, "heartbeat_ping") == 0) {
        char timestamp[64] = {0};
        char correlation_id[64] = {0};
        bool has_timestamp = json_extract_string(payload, "timestamp", timestamp, sizeof(timestamp)) ||
                             json_extract_string(payload, "ts", timestamp, sizeof(timestamp));
        bool has_correlation = json_extract_string(payload, "correlation_id", correlation_id, sizeof(correlation_id));

        uint32_t free_ram = esp_get_free_heap_size();
        uint32_t min_free_ram = esp_get_minimum_free_heap_size();
        int8_t rssi = 0;
        wifi_ap_record_t ap_info;
        if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK) {
            rssi = ap_info.rssi;
        }

        char ack[512];
        if (has_correlation) {
            snprintf(ack, sizeof(ack),
                     "{\"type\":\"heartbeat_pong\",\"correlation_id\":\"%s\",\"ts\":\"%s\",\"metrics\":{\"free_ram\":%u,\"min_free_ram\":%u,\"wifi_rssi\":%d}}",
                     correlation_id,
                     has_timestamp ? timestamp : "",
                     (unsigned)free_ram,
                     (unsigned)min_free_ram,
                     rssi);
        } else {
            snprintf(ack, sizeof(ack),
                     "{\"type\":\"heartbeat_ack\",\"status\":\"ok\",\"timestamp\":\"%s\",\"metrics\":{\"free_ram\":%u,\"min_free_ram\":%u,\"wifi_rssi\":%d}}",
                     has_timestamp ? timestamp : "",
                     (unsigned)free_ram,
                     (unsigned)min_free_ram,
                     rssi);
        }

        esp_err_t ret = ws_send_text(req, ack);
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "Heartbeat acknowledged (engine=%s, free_ram=%uB, rssi=%ddBm)",
                     s_active_engine_id[0] ? s_active_engine_id : "unknown",
                     (unsigned)free_ram,
                     rssi);
        }
        return ret;
    }

    if (strcmp(type, "capabilities_request") == 0) {
        return ws_send_capabilities_manifest(req);
    }

    char* response = bunny_protocol_handle_incoming(payload);
    if (response) {
        esp_err_t send_ret = ws_send_text(req, response);
        bunny_protocol_free_message(response);
        return send_ret;
    }

    ESP_LOGI(TAG, "WebSocket message received (engine=%s): %s",
             s_active_engine_id[0] ? s_active_engine_id : "unknown",
             payload);
    return ESP_OK;
}

static esp_err_t ws_handler(httpd_req_t* req)
{
    int client_fd = httpd_req_to_sockfd(req);

    if (req->method == HTTP_GET) {
        bool reject = false;
        int active_fd_copy = -1;
        portENTER_CRITICAL(&s_session_mux);
        if (s_active_client_fd >= 0 && s_active_client_fd != client_fd) {
            reject = true;
            active_fd_copy = s_active_client_fd;
        } else if (s_active_client_fd < 0) {
            s_active_client_fd = client_fd;
            s_app_handshake_ok = false;
            s_ws_connected = false;
            s_active_engine_id[0] = '\0';
            s_last_activity_time = esp_timer_get_time();
        }
        portEXIT_CRITICAL(&s_session_mux);

        if (reject) {
            ESP_LOGW(TAG, "Rejecting second motor connection (active_fd=%d incoming_fd=%d)",
                     active_fd_copy, client_fd);
            httpd_resp_set_status(req, "409 Conflict");
            httpd_resp_set_type(req, "application/json");
            httpd_resp_sendstr(req,
                              "{\"error\":\"ENGINE_ALREADY_CONNECTED\",\"message\":\"only one motor can connect at a time\"}");
            return ESP_FAIL;
        }

        ESP_LOGI(TAG, "Reserved WebSocket session for motor fd=%d", client_fd);
        ESP_LOGI(TAG, "WebSocket handshake completed from %s", req->uri);
        return ESP_OK;
    }

    httpd_ws_frame_t ws_pkt = {
        .final = true,
        .fragmented = false,
        .len = 0,
        .type = HTTPD_WS_TYPE_TEXT,
        .payload = NULL,
    };

    esp_err_t ret = httpd_ws_recv_frame(req, &ws_pkt, 0);
    if (ret != ESP_OK) {
        if (client_fd == s_active_client_fd) {
            reset_active_session("websocket read length failed");
        }
        ESP_LOGE(TAG, "WebSocket read length failed: %s", esp_err_to_name(ret));
        return ret;
    }

    int active_fd = -1;
    portENTER_CRITICAL(&s_session_mux);
    active_fd = s_active_client_fd;
    portEXIT_CRITICAL(&s_session_mux);

    if (active_fd >= 0 && client_fd != active_fd) {
        ESP_LOGW(TAG, "Dropping frame from non-active motor fd=%d", client_fd);
        return ESP_FAIL;
    }

    if (active_fd < 0) {
        portENTER_CRITICAL(&s_session_mux);
        s_active_client_fd = client_fd;
        s_app_handshake_ok = false;
        s_ws_connected = false;
        s_last_activity_time = esp_timer_get_time();
        portEXIT_CRITICAL(&s_session_mux);
    }

    if (ws_pkt.type == HTTPD_WS_TYPE_CLOSE) {
        reset_active_session("peer closed websocket");
        return ESP_OK;
    }

    if (ws_pkt.type == HTTPD_WS_TYPE_PING && ws_pkt.len == 0) {
        mark_activity();
        httpd_ws_frame_t pong_frame = {
            .final = true,
            .fragmented = false,
            .type = HTTPD_WS_TYPE_PONG,
            .payload = NULL,
            .len = 0,
        };
        esp_err_t send_ret = httpd_ws_send_frame(req, &pong_frame);
        if (send_ret == ESP_OK) {
            ESP_LOGD(TAG, "Responded to WS PING (0 bytes) with PONG");
        }
        return send_ret;
    }

    if (ws_pkt.type == HTTPD_WS_TYPE_PONG && ws_pkt.len == 0) {
        mark_activity();
        return ESP_OK;
    }

    if (ws_pkt.len > 0) {
        uint8_t* buf = (uint8_t*)malloc(ws_pkt.len + 1);
        if (!buf) {
            ESP_LOGE(TAG, "No memory for WebSocket frame");
            return ESP_ERR_NO_MEM;
        }

        ws_pkt.payload = buf;
        ret = httpd_ws_recv_frame(req, &ws_pkt, ws_pkt.len);
        if (ret == ESP_OK) {
            buf[ws_pkt.len] = '\0';
            mark_activity();

            if (ws_pkt.type == HTTPD_WS_TYPE_PING) {
                httpd_ws_frame_t pong_frame = {
                    .final = true,
                    .fragmented = false,
                    .type = HTTPD_WS_TYPE_PONG,
                    .payload = buf,
                    .len = ws_pkt.len,
                };
                ret = httpd_ws_send_frame(req, &pong_frame);
                if (ret == ESP_OK) {
                    ESP_LOGD(TAG, "Responded to WS PING with PONG (%u bytes)", (unsigned)ws_pkt.len);
                } else {
                    ESP_LOGW(TAG, "Failed to send WS PONG: %s", esp_err_to_name(ret));
                }
            } else if (ws_pkt.type == HTTPD_WS_TYPE_PONG) {
                ESP_LOGD(TAG, "Received WS PONG (%u bytes)", (unsigned)ws_pkt.len);
            } else if (ws_pkt.type == HTTPD_WS_TYPE_TEXT) {
                bool handshake_ok = false;
                portENTER_CRITICAL(&s_session_mux);
                handshake_ok = s_app_handshake_ok;
                portEXIT_CRITICAL(&s_session_mux);

                if (!handshake_ok) {
                    ret = ws_handle_app_handshake(req, (const char*)buf);
                    if (ret != ESP_OK) {
                        reset_active_session("app handshake rejected");
                    }
                } else {
                    ret = ws_handle_post_handshake_text(req, (const char*)buf);
                    if (ret != ESP_OK) {
                        reset_active_session("post-handshake message handling failed");
                    }
                }
            }
        } else {
            if (client_fd == s_active_client_fd) {
                reset_active_session("websocket read failed");
            }
            ESP_LOGE(TAG, "WebSocket read failed: %s", esp_err_to_name(ret));
        }

        free(buf);
    }

    return ret;
}

void bunny_network_init(void)
{
    const bunny_config_t* cfg = bunny_config_get();
    if (cfg && cfg->webhook.path) {
        strncpy(s_ws_path, cfg->webhook.path, sizeof(s_ws_path) - 1);
        s_ws_path[sizeof(s_ws_path) - 1] = '\0';
    }

    if (cfg && cfg->security.auth_token) {
        size_t tok_len = strlen(cfg->security.auth_token);
        if (tok_len > 127) {
            ESP_LOGE(TAG, "security.auth_token exceeds maximum supported length of 127 chars (length=%u); handshakes will fail", (unsigned)tok_len);
        }
    }

    ESP_LOGI(TAG, "Network initialized (websocket path=%s)", s_ws_path);
    bunny_protocol_init();
}

void bunny_network_connect(void)
{
    if (s_server) {
        ESP_LOGW(TAG, "WebSocket server already running");
        return;
    }

    const bunny_config_t* cfg = bunny_config_get();
    httpd_config_t http_cfg = HTTPD_DEFAULT_CONFIG();
    if (cfg) {
        http_cfg.server_port = cfg->webhook.port;
        if (cfg->webhook.session_timeout_ms > 0) {
            s_session_timeout_ms = cfg->webhook.session_timeout_ms;
        }
    }
    http_cfg.close_fn = ws_session_close_fn;

    esp_err_t err = httpd_start(&s_server, &http_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start WebSocket server: %s", esp_err_to_name(err));
        s_server = NULL;
        return;
    }

    httpd_uri_t ws_uri = {
        .uri = s_ws_path,
        .method = HTTP_GET,
        .handler = ws_handler,
        .user_ctx = NULL,
        .is_websocket = true,
        .handle_ws_control_frames = true,
        .supported_subprotocol = NULL,
    };

    err = httpd_register_uri_handler(s_server, &ws_uri);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register WebSocket URI: %s", esp_err_to_name(err));
        httpd_stop(s_server);
        s_server = NULL;
        return;
    }

    if (!s_inactivity_timer) {
        esp_timer_create_args_t timer_args = {
            .callback = session_inactivity_timer_cb,
            .arg = NULL,
            .name = "bunny_ws_timeout",
        };
        esp_err_t terr = esp_timer_create(&timer_args, &s_inactivity_timer);
        if (terr == ESP_OK) {
            esp_timer_start_periodic(s_inactivity_timer, 1000000); // 1s
            ESP_LOGI(TAG, "WebSocket inactivity timer started (timeout=%u ms)",
                     (unsigned)s_session_timeout_ms);
        } else {
            ESP_LOGE(TAG, "Failed to create inactivity timer: %s", esp_err_to_name(terr));
        }
    }

    ESP_LOGI(TAG, "WebSocket server listening on port %u path %s (session_timeout=%u ms)",
             (unsigned)http_cfg.server_port, s_ws_path, (unsigned)s_session_timeout_ms);
}

bool bunny_network_ws_connected(void)
{
    portENTER_CRITICAL(&s_session_mux);
    bool ret = s_ws_connected;
    portEXIT_CRITICAL(&s_session_mux);
    return ret;
}
