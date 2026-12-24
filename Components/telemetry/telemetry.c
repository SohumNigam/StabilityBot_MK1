#include "esp_http_server.h"
#include "esp_log.h"
#include "telemetry.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define WS_TAG "WS"
#define MAX_WS_CLIENTS 4

extern float target_angle;

telemetry_t g_telemetry = {0};
SemaphoreHandle_t g_telemetry_mutex = NULL;

// Store connected WebSocket file descriptors
static int ws_fds[MAX_WS_CLIENTS] = {-1, -1, -1, -1};
static httpd_handle_t server_handle = NULL;

static inline float fin(float x) { return isfinite(x) ? x : 0.1f; }   // needs <math.h>


static esp_err_t ws_handler(httpd_req_t *req) {
    if (req->method == HTTP_GET) {
        int fd = httpd_req_to_sockfd(req);
        for (int i = 0; i < MAX_WS_CLIENTS; i++) {
            if (ws_fds[i] == -1) { ws_fds[i] = fd; break; }
        }
        return ESP_OK;
    }

    // First call: get frame length, no payload buffer
    httpd_ws_frame_t frame = {
        .type    = HTTPD_WS_TYPE_TEXT,
        .payload = NULL,
        .len     = 0,
    };

    esp_err_t ret = httpd_ws_recv_frame(req, &frame, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(WS_TAG, "Failed to get frame length: %s", esp_err_to_name(ret));
        return ret;
    }

    if (frame.len == 0) return ESP_OK; // empty frame, ignore

    // Second call: allocate exact size and read payload
    uint8_t *buf = calloc(1, frame.len + 1);
    if (!buf) return ESP_ERR_NO_MEM;

    frame.payload = buf;
    ret = httpd_ws_recv_frame(req, &frame, frame.len);
    if (ret != ESP_OK) {
        ESP_LOGE(WS_TAG, "Failed to read payload: %s", esp_err_to_name(ret));
        free(buf);
        return ret;
    }

    char *payload = (char *)buf;
    ESP_LOGI(WS_TAG, "Received: %s", payload);

    if (strstr(payload, "\"cmd\":\"target\"")) {
        char *ap = strstr(payload, "\"angle\":");
        if (ap) target_angle = strtof(ap + 8, NULL);
        ESP_LOGI(WS_TAG, "Target -> %.2f deg", target_angle);
    }

    free(buf);
    return ESP_OK;
}

void ws_broadcast_telemetry(void) {
    static int n = 0;
    bool log = (++n % 20 == 0);          // ~1 Hz at your 20 Hz task

    if (!server_handle) { if (log) ESP_LOGW(WS_TAG, "no server_handle"); return; }

    telemetry_t t;
    if (xSemaphoreTake(g_telemetry_mutex, pdMS_TO_TICKS(5)) != pdTRUE) {
        if (log) ESP_LOGW(WS_TAG, "mutex timeout");
        return;
    }
    t = g_telemetry;
    xSemaphoreGive(g_telemetry_mutex);

    t.pitch = fin(t.pitch); t.err = fin(t.err); t.total_offset = fin(t.total_offset);
    t.dt_ms = fin(t.dt_ms); t.term1 = fin(t.term1); t.term2 = fin(t.term2);
    t.k1 = fin(t.k1); t.k2 = fin(t.k2);
    t.term3 = fin(t.term3); t.term4 = fin(t.term4); t.term5 = fin(t.term5);
    t.k3 = fin(t.k3); t.k4 = fin(t.k4); t.k5 = fin(t.k5);

    char buf[512];
    int len = snprintf(buf, sizeof(buf),
        "{\"pitch\":%.2f,\"err\":%.2f,\"offset\":%.2f,\"speed_l\":%d,\"speed_r\":%d,\"dt\":%.2f,"
        "\"target\":%.2f,\"t1\":%.3f,\"t2\":%.3f,\"t3\":%.3f,\"t4\":%.3f,\"t5\":%.3f,"
        "\"k1\":%.4f,\"k2\":%.4f,\"k3\":%.4f,\"k4\":%.4f,\"k5\":%.4f}",
        t.pitch, t.err, t.total_offset, t.motor_speed_l, t.motor_speed_r, t.dt_ms,
        target_angle, t.term1, t.term2, t.term3, t.term4, t.term5,
        t.k1, t.k2, t.k3, t.k4, t.k5);
    if (len < 0 || len >= (int)sizeof(buf)) return;   // never send a truncated packet

    httpd_ws_frame_t frame = {
        .type    = HTTPD_WS_TYPE_TEXT,
        .payload = (uint8_t *)buf,
        .len     = len,
    };

    int fds[8];
    size_t nfds = 8;
    int ws_clients = 0;
    esp_err_t lr = httpd_get_client_list(server_handle, &nfds, fds);
    if (lr != ESP_OK) {
        if (log) ESP_LOGW(WS_TAG, "get_client_list failed: %s", esp_err_to_name(lr));
    } else {
        for (size_t i = 0; i < nfds; i++) {
            if (httpd_ws_get_fd_info(server_handle, fds[i]) != HTTPD_WS_CLIENT_WEBSOCKET) continue;
            ws_clients++;
            esp_err_t ret = httpd_ws_send_frame_async(server_handle, fds[i], &frame);
            if (ret != ESP_OK) ESP_LOGW(WS_TAG, "send to fd %d failed: %s", fds[i], esp_err_to_name(ret));
        }
    }
    //if (log) ESP_LOGI(WS_TAG, "bcast: open_socks=%d ws_clients=%d pitch=%.2f", (int)nfds, ws_clients, t.pitch);
}

static esp_err_t root_handler(httpd_req_t *req) {
    FILE *f = fopen("/web/index.html", "r");
    if (!f) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "File not found");
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, "text/html");

    char buf[512];
    size_t bytes_read;
    while ((bytes_read = fread(buf, 1, sizeof(buf), f)) > 0) {
        httpd_resp_send_chunk(req, buf, bytes_read);
    }
    fclose(f);

    httpd_resp_send_chunk(req, NULL, 0); // terminate chunked response
    return ESP_OK;
}

void ws_server_start(void) {
    g_telemetry_mutex = xSemaphoreCreateMutex();

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;

    ESP_ERROR_CHECK(httpd_start(&server_handle, &config));

    httpd_uri_t root = { .uri = "/", .method = HTTP_GET, .handler = root_handler };
    httpd_uri_t ws   = {
        .uri          = "/ws",
        .method       = HTTP_GET,
        .handler      = ws_handler,
        .is_websocket = true
    };
    httpd_register_uri_handler(server_handle, &root);
    httpd_register_uri_handler(server_handle, &ws);
}