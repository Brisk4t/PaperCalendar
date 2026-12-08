#include "portal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "buttons.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "google.h"
#include "settings.h"
#include "wifi.h"

#define BODY_MAX 3000
#define MAX_NETWORKS 20
#define HOTSPOT_IP "192.168.4.1"

extern const char index_html[] asm("_binary_index_html_start");

static httpd_handle_t server;
static char request_ssid[33], request_pass[65];
static volatile bool wifi_requested, finished;
static volatile portal_wifi_t wifi_state;
static int64_t last_used;

// ---------------------------------------------------------------- helpers

// True if the page was opened at the board's own address, not under some other name
static bool host_is_ours(httpd_req_t *req)
{
    char host[32] = "", ip[16];
    wifi_ip(ip);
    httpd_req_get_hdr_value_str(req, "Host", host, sizeof host);
    return strcmp(host, HOTSPOT_IP) == 0 || strcmp(host, ip) == 0;
}

// Keeps other websites from sending commands: they can't set this header, or fake the address
static bool authorized(httpd_req_t *req)
{
    if (!httpd_req_get_hdr_value_len(req, "X-Setup") || !host_is_ours(req)) {
        httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Open this page at the address on the display");
        return false;
    }
    last_used = esp_timer_get_time();
    return true;
}

static esp_err_t reply_error(httpd_req_t *req, const char *message)
{
    httpd_resp_set_status(req, "400 Bad Request");
    return httpd_resp_sendstr(req, message);
}

// Reads a form body; the caller frees it. Replies and returns NULL on failure.
static char *read_form(httpd_req_t *req)
{
    if (!authorized(req)) return NULL;
    char *body = req->content_len < BODY_MAX ? calloc(1, req->content_len + 1) : NULL;
    for (size_t got = 0; body && got < req->content_len;) {
        int n = httpd_req_recv(req, body + got, req->content_len - got);
        if (n <= 0) {
            free(body);
            body = NULL;
        }
        else {
            got += n;
        }
    }
    if (!body) reply_error(req, "Bad request");
    return body;
}

static int hex(char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; }

// Gets one form field, URL-decoded. False if missing or too long.
static bool field(const char *body, const char *name, char *out, size_t size)
{
    char *raw = malloc(BODY_MAX);
    bool ok = httpd_query_key_value(body, name, raw, BODY_MAX) == ESP_OK;
    size_t n = 0;
    for (const char *p = raw; ok && *p; p++) {
        char c = *p == '+' ? ' ' : *p;
        if (*p == '%' && p[1] && p[2]) {
            c = hex(p[1]) << 4 | hex(p[2]);
            p += 2;
        }
        if (n + 1 >= size) {
            ok = false;
            break;
        }
        out[n++] = c;
    }
    if (ok) out[n] = 0;
    free(raw);
    return ok;
}

static int number(const char *body, const char *name, int min, int max, int fallback)
{
    char s[12];
    if (!field(body, name, s, sizeof s)) return fallback;
    int v = atoi(s);
    return v < min || v > max ? fallback : v;
}

// Sends a JSON string literal; network names can contain anything
static void send_json_string(httpd_req_t *req, const char *s)
{
    char out[8];
    httpd_resp_sendstr_chunk(req, "\"");
    for (; *s; s++) {
        snprintf(out, sizeof out, (uint8_t)*s < 32 || *s == '"' || *s == '\\' ? "\\u%04x" : "%c", (uint8_t)*s);
        httpd_resp_sendstr_chunk(req, out);
    }
    httpd_resp_sendstr_chunk(req, "\"");
}

// ---------------------------------------------------------------- pages

static esp_err_t get_index(httpd_req_t *req)
{
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, index_html);
}

// Anything unknown. On the hotspot, requests for other sites are the phone checking for a login
// page, and this is what makes it open ours.
static esp_err_t get_other(httpd_req_t *req, httpd_err_code_t err)
{
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", host_is_ours(req) ? "/" : "http://" HOTSPOT_IP "/");
    return httpd_resp_sendstr(req, "Opening setup");
}

static esp_err_t get_root(httpd_req_t *req) { return host_is_ours(req) ? get_index(req) : get_other(req, 0); }

static esp_err_t get_status(httpd_req_t *req)
{
    if (!authorized(req)) return ESP_OK;
    static const char *const states[] = {"idle", "connecting", "ok", "failed"};
    char buf[420], ip[16];
    const uint8_t(*a)[3] = settings.actions;
    wifi_ip(ip);
    httpd_resp_set_type(req, "application/json");
    snprintf(buf, sizeof buf,
             "{\"wifi\":\"%s\",\"online\":%s,\"ip\":\"%s\",\"client\":%s,\"view\":%d,\"week_start\":%d,\"clock_24h\":%d,"
             "\"fast\":%d,\"refresh\":%d,\"quiet_from\":%d,\"quiet_to\":%d,\"pins\":[%d,%d],\"pressed\":%lu,"
             "\"actions\":[%d,%d,%d,%d,%d,%d],\"action_names\":[",
             states[wifi_state], wifi_connected() ? "true" : "false", ip,
             settings.client_id[0] ? "true" : "false", settings.view, settings.week_start, settings.clock_24h,
             settings.fast_refresh, settings.refresh_min, settings.quiet_from, settings.quiet_to, settings.button_pins[0],
             settings.button_pins[1], (unsigned long)buttons_pressed_pins(), a[0][0], a[0][1], a[0][2], a[1][0], a[1][1], a[1][2]);
    httpd_resp_sendstr_chunk(req, buf);
    for (int i = 0; i < ACTION_COUNT; i++) {
        if (i) httpd_resp_sendstr_chunk(req, ",");
        send_json_string(req, action_names[i]);
    }
    // each color's style, and which colors the synced calendars and events use
    uint32_t used = 0;
    for (uint32_t i = 0; i < cal_store.calendar_count; i++) used |= 1u << cal_store.calendars[i].color;
    for (uint32_t i = 0; i < cal_store.count; i++) {
        if (cal_store.events[i].color < COLOR_COUNT) used |= 1u << cal_store.events[i].color;
    }
    snprintf(buf, sizeof buf, "],\"bars\":%d,\"colors_used\":%lu,\"colors\":[", settings.bar_style, (unsigned long)used);
    httpd_resp_sendstr_chunk(req, buf);
    for (int i = 0; i < COLOR_COUNT; i++) {
        snprintf(buf, sizeof buf, i ? ",%d" : "%d", settings.color_styles[i]);
        httpd_resp_sendstr_chunk(req, buf);
    }
    httpd_resp_sendstr_chunk(req, "],\"accounts\":[");
    for (int i = 0; i < settings_account_count(); i++) {
        httpd_resp_sendstr_chunk(req, i ? ",{\"email\":" : "{\"email\":");
        send_json_string(req, settings.accounts[i].email);
        httpd_resp_sendstr_chunk(req, settings.accounts[i].signed_out ? ",\"out\":true}" : ",\"out\":false}");
    }
    httpd_resp_sendstr_chunk(req, "],\"ssid\":");
    send_json_string(req, settings.wifi_ssid);
    httpd_resp_sendstr_chunk(req, "}");
    return httpd_resp_sendstr_chunk(req, NULL);
}

static esp_err_t get_scan(httpd_req_t *req)
{
    if (!authorized(req)) return ESP_OK;
    wifi_network_t *nets = calloc(MAX_NETWORKS, sizeof *nets);
    int n = nets ? wifi_scan(nets, MAX_NETWORKS) : 0;
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr_chunk(req, "[");
    for (int i = 0; i < n; i++) {
        if (i) httpd_resp_sendstr_chunk(req, ",");
        send_json_string(req, nets[i].ssid);
    }
    free(nets);
    httpd_resp_sendstr_chunk(req, "]");
    return httpd_resp_sendstr_chunk(req, NULL);
}

static esp_err_t post_wifi(httpd_req_t *req)
{
    char *body = read_form(req);
    if (!body) return ESP_OK;
    bool ok = !wifi_requested && wifi_state != PORTAL_WIFI_CONNECTING &&
              field(body, "ssid", request_ssid, sizeof request_ssid) && request_ssid[0];
    if (ok && !field(body, "pass", request_pass, sizeof request_pass)) request_pass[0] = 0;
    free(body);
    if (!ok) return reply_error(req, "Pick a network first");
    wifi_state = PORTAL_WIFI_CONNECTING;
    wifi_requested = true;
    return httpd_resp_sendstr(req, "");
}

// Saves the OAuth client if one was entered, and returns the sign-in address
static esp_err_t post_google_start(httpd_req_t *req)
{
    char *body = read_form(req);
    if (!body) return ESP_OK;
    char id[sizeof settings.client_id] = "", secret[sizeof settings.client_secret] = "";
    if (field(body, "id", id, sizeof id) && field(body, "secret", secret, sizeof secret) && id[0] && secret[0]) {
        strlcpy(settings.client_id, id, sizeof settings.client_id);
        strlcpy(settings.client_secret, secret, sizeof settings.client_secret);
        settings_save();
    }
    free(body);
    if (!settings.client_id[0]) return reply_error(req, "Enter the client ID and secret first");
    char *url = malloc(1024);
    google_auth_url(url, 1024);
    httpd_resp_sendstr(req, url);
    free(url);
    return ESP_OK;
}

static esp_err_t post_google_finish(httpd_req_t *req)
{
    char *body = read_form(req), *url = malloc(BODY_MAX), error[240] = "Paste the address first";
    if (!body) {
        free(url);
        return ESP_OK;
    }
    bool ok = field(body, "url", url, BODY_MAX) && google_finish_sign_in(url, error, sizeof error);
    free(body);
    free(url);
    return ok ? httpd_resp_sendstr(req, "") : reply_error(req, error);
}

static esp_err_t post_google_remove(httpd_req_t *req)
{
    char *body = read_form(req);
    if (!body) return ESP_OK;
    google_remove_account(number(body, "index", 0, MAX_ACCOUNTS - 1, -1));
    free(body);
    return httpd_resp_sendstr(req, "");
}

static esp_err_t post_settings(httpd_req_t *req)
{
    char *body = read_form(req), name[4] = "a0";
    if (!body) return ESP_OK;
    char tz[sizeof settings.tz];
    if (field(body, "tz", tz, sizeof tz) && tz[0]) strlcpy(settings.tz, tz, sizeof settings.tz);
    settings.view = number(body, "view", 0, 4, settings.view);
    settings.week_start = number(body, "week_start", 0, 1, settings.week_start);
    settings.clock_24h = number(body, "clock_24h", 0, 1, settings.clock_24h);
    settings.fast_refresh = number(body, "fast", 0, 1, settings.fast_refresh);
    settings.refresh_min = number(body, "refresh", 5, 720, settings.refresh_min);
    settings.quiet_from = number(body, "quiet_from", 0, 23, settings.quiet_from);
    settings.quiet_to = number(body, "quiet_to", 0, 23, settings.quiet_to);
    settings.button_pins[0] = number(body, "pin0", -1, 9, settings.button_pins[0]);
    settings.button_pins[1] = number(body, "pin1", -1, 9, settings.button_pins[1]);
    for (int i = 0; i < 6; i++) {
        name[1] = '0' + i;
        settings.actions[i / 3][i % 3] = number(body, name, 0, ACTION_COUNT - 1, settings.actions[i / 3][i % 3]);
    }
    settings.bar_style = number(body, "bars", 0, STYLE_COUNT, settings.bar_style);
    for (int i = 0; i < COLOR_COUNT; i++) {
        snprintf(name, sizeof name, "c%d", i);
        settings.color_styles[i] = number(body, name, 0, STYLE_COUNT - 1, settings.color_styles[i]);
    }
    free(body);
    buttons_set_pins(settings.button_pins);
    settings_save();
    return httpd_resp_sendstr(req, "");
}

static esp_err_t post_done(httpd_req_t *req)
{
    char *body = read_form(req);
    if (!body) return ESP_OK;
    free(body);
    httpd_resp_sendstr(req, "");
    finished = true;
    return ESP_OK;
}

// ---------------------------------------------------------------- lifecycle

void portal_start(void)
{
    static const httpd_uri_t routes[] = {
        {.uri = "/", .method = HTTP_GET, .handler = get_root},
        {.uri = "/api/status", .method = HTTP_GET, .handler = get_status},
        {.uri = "/api/scan", .method = HTTP_GET, .handler = get_scan},
        {.uri = "/api/wifi", .method = HTTP_POST, .handler = post_wifi},
        {.uri = "/api/google/start", .method = HTTP_POST, .handler = post_google_start},
        {.uri = "/api/google/finish", .method = HTTP_POST, .handler = post_google_finish},
        {.uri = "/api/google/remove", .method = HTTP_POST, .handler = post_google_remove},
        {.uri = "/api/settings", .method = HTTP_POST, .handler = post_settings},
        {.uri = "/api/done", .method = HTTP_POST, .handler = post_done},
    };
    finished = wifi_requested = false;
    wifi_state = PORTAL_WIFI_IDLE;
    last_used = esp_timer_get_time();
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.max_uri_handlers = sizeof routes / sizeof *routes;
    cfg.stack_size = 10240; // runs the TLS handshake with Google
    cfg.lru_purge_enable = true;
    ESP_ERROR_CHECK(httpd_start(&server, &cfg));
    for (size_t i = 0; i < sizeof routes / sizeof *routes; i++) httpd_register_uri_handler(server, &routes[i]);
    httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, get_other);
}

void portal_stop(void)
{
    httpd_stop(server);
    server = NULL;
}

bool portal_take_wifi_request(const char **ssid, const char **pass)
{
    if (!wifi_requested) return false;
    wifi_requested = false;
    *ssid = request_ssid;
    *pass = request_pass;
    return true;
}

void portal_set_wifi_state(portal_wifi_t state) { wifi_state = state; }
bool portal_finished(void) { return finished; }
uint32_t portal_idle_s(void) { return (esp_timer_get_time() - last_used) / 1000000; }
