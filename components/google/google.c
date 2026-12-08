#include "google.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

#include "esp_attr.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_rom_crc.h"
#include "gcal_parse.h"
#include "mbedtls/base64.h"
#include "psa/crypto.h"
#include "settings.h"

#define TOKEN_URL "https://oauth2.googleapis.com/token"
#define API_URL "https://www.googleapis.com/calendar/v3"
#define SCOPE "https://www.googleapis.com/auth/calendar.readonly"
#define REDIRECT "http://localhost" // nothing listens there: the user copies the address back
#define TOKEN_LEN 2100      // Google's documented maximum
#define CACHED_TOKEN_LEN 640 // what they are in practice, with room to spare
#define URL_LEN 1600

static const char *TAG = "google";
// Kept through deep sleep, which saves a TLS handshake per sync. Longer tokens just aren't cached.
static RTC_DATA_ATTR struct {
    char token[CACHED_TOKEN_LEN];
    time_t expires;
} cache[MAX_ACCOUNTS];
static char *tokens[MAX_ACCOUNTS]; // this sync's access tokens, NULL for accounts that can't be used
static char pkce_verifier[65], oauth_state[17];

// ---------------------------------------------------------------- HTTP

// Google's Date header is accurate enough for a calendar, so there's no need for NTP
static void set_clock(const char *date)
{
    char mon[4];
    int d, y, h, m, s;
    static const char names[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    if (sscanf(date, "%*3s, %d %3s %d %d:%d:%d", &d, mon, &y, &h, &m, &s) != 6) return;
    const char *p = strstr(names, mon);
    if (!p) return;
    struct timeval tv = {.tv_sec = (time_t)cal_day_from_civil(y, (p - names) / 3 + 1, d) * 86400 + h * 3600 + m * 60 + s};
    settimeofday(&tv, NULL);
}

static esp_err_t on_http(esp_http_client_event_t *ev)
{
    if (ev->event_id == HTTP_EVENT_ON_HEADER && strcasecmp(ev->header_key, "Date") == 0) set_clock(ev->header_value);
    if (ev->event_id == HTTP_EVENT_ON_DATA && ev->user_data) json_stream_feed(ev->user_data, ev->data, ev->data_len);
    return ESP_OK;
}

static esp_http_client_handle_t http_open(const char *url)
{
    esp_http_client_config_t cfg = {
        .url = url,
        .event_handler = on_http,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 15000,
        .buffer_size = 2048,
        .buffer_size_tx = 4096, // long URLs and tokens
        .keep_alive_enable = true,
    };
    return esp_http_client_init(&cfg);
}

// Returns the HTTP status, or -1 without a connection
static int http_run(esp_http_client_handle_t c, json_stream_t *js)
{
    esp_http_client_set_user_data(c, js);
    esp_err_t err = esp_http_client_perform(c);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "request failed: %s", esp_err_to_name(err));
        return -1;
    }
    return esp_http_client_get_status_code(c);
}

// Appends src to dst, percent-encoded
static void append_encoded(char *dst, size_t size, const char *src)
{
    size_t n = strlen(dst);
    for (; *src && n + 4 < size; src++) {
        bool plain = (*src >= '0' && *src <= '9') || (*src >= 'a' && *src <= 'z') || (*src >= 'A' && *src <= 'Z') ||
                     strchr("-._~", *src);
        n += sprintf(dst + n, plain ? "%c" : "%%%02X", (uint8_t)*src);
    }
}

static void append_param(char *dst, size_t size, const char *name, const char *value)
{
    strlcat(dst, name, size);
    append_encoded(dst, size, value);
}

// ---------------------------------------------------------------- tokens

typedef struct {
    json_stream_t js;
    char buf[TOKEN_LEN];
    char access[TOKEN_LEN], refresh[512], error[40], detail[120];
    bool has_scope;
    int expires_in;
} token_reply_t;

static void on_token(void *ctx, json_stream_t *js, json_event_t ev, const char *v)
{
    token_reply_t *r = ctx;
    if (ev != JSON_VALUE) return;
    if (json_path_is(js, "access_token")) strlcpy(r->access, v, sizeof r->access);
    if (json_path_is(js, "expires_in")) r->expires_in = atoi(v);
    if (json_path_is(js, "refresh_token")) strlcpy(r->refresh, v, sizeof r->refresh);
    if (json_path_is(js, "scope")) r->has_scope = strstr(v, SCOPE) != NULL;
    if (json_path_is(js, "error")) strlcpy(r->error, v, sizeof r->error);
    if (json_path_is(js, "error_description")) strlcpy(r->detail, v, sizeof r->detail);
}

// Posts to the token endpoint; params is the part specific to the grant type
static int request_token(token_reply_t *r, const char *params)
{
    char *body = calloc(1, URL_LEN);
    append_param(body, URL_LEN, "client_id=", settings.client_id);
    append_param(body, URL_LEN, "&client_secret=", settings.client_secret);
    strlcat(body, params, URL_LEN);
    json_stream_init(&r->js, r->buf, sizeof r->buf, on_token, r);
    esp_http_client_handle_t c = http_open(TOKEN_URL);
    esp_http_client_set_method(c, HTTP_METHOD_POST);
    esp_http_client_set_header(c, "Content-Type", "application/x-www-form-urlencoded");
    esp_http_client_set_post_field(c, body, strlen(body));
    int status = http_run(c, &r->js);
    esp_http_client_cleanup(c);
    free(body);
    if (status != 200) ESP_LOGE(TAG, "token request: status %d, %s %s", status, r->error, r->detail);
    return status;
}

static void forget_tokens(void)
{
    memset(cache, 0, sizeof cache);
    for (int i = 0; i < MAX_ACCOUNTS; i++) {
        free(tokens[i]);
        tokens[i] = NULL;
    }
}

static google_result_t login(int i)
{
    account_t *account = &settings.accounts[i];
    free(tokens[i]);
    tokens[i] = NULL;
    if (cache[i].token[0] && time(NULL) < cache[i].expires) {
        tokens[i] = strdup(cache[i].token);
        return GOOGLE_OK;
    }
    token_reply_t *r = calloc(1, sizeof *r);
    char *params = calloc(1, URL_LEN);
    append_param(params, URL_LEN, "&grant_type=refresh_token&refresh_token=", account->refresh_token);
    int status = request_token(r, params);
    google_result_t result = status < 0 ? GOOGLE_NO_NETWORK : GOOGLE_ERROR;
    cache[i].token[0] = 0;
    if (strcmp(r->error, "invalid_grant") == 0 || strstr(r->error, "_client")) result = GOOGLE_SIGNED_OUT;
    if (status == 200 && r->access[0]) {
        result = GOOGLE_OK;
        tokens[i] = strdup(r->access);
        if (strlen(r->access) < CACHED_TOKEN_LEN) strcpy(cache[i].token, r->access);
        cache[i].expires = time(NULL) + r->expires_in - 120;
    }
    // remembered so the setup page can show which account it is
    if ((result == GOOGLE_OK || result == GOOGLE_SIGNED_OUT) && account->signed_out != (result == GOOGLE_SIGNED_OUT)) {
        account->signed_out = result == GOOGLE_SIGNED_OUT;
        settings_save();
    }
    free(params);
    free(r);
    return result;
}

google_result_t google_login(void)
{
    bool any = false;
    for (int i = 0; i < settings_account_count(); i++) {
        google_result_t r = login(i);
        if (r == GOOGLE_NO_NETWORK || r == GOOGLE_ERROR) return r; // would leave a gap: keep the old calendar
        if (r == GOOGLE_OK) any = true;
    }
    return any ? GOOGLE_OK : GOOGLE_SIGNED_OUT;
}

void google_remove_account(int index)
{
    int n = settings_account_count();
    if (index < 0 || index >= n) return;
    memmove(&settings.accounts[index], &settings.accounts[index + 1], (n - 1 - index) * sizeof(account_t));
    memset(&settings.accounts[n - 1], 0, sizeof(account_t));
    settings_save();
    forget_tokens(); // they're stored by position
}

// ---------------------------------------------------------------- sign-in

static void random_hex(char *out, int chars)
{
    for (int i = 0; i < chars; i++) out[i] = "0123456789abcdef"[esp_random() & 15];
    out[chars] = 0;
}

void google_auth_url(char *out, size_t size)
{
    random_hex(pkce_verifier, 64);
    random_hex(oauth_state, 16);
    // PKCE challenge: base64url(sha256(verifier)), without padding
    uint8_t hash[32], challenge[48];
    size_t n;
    psa_crypto_init();
    psa_hash_compute(PSA_ALG_SHA_256, (uint8_t *)pkce_verifier, 64, hash, sizeof hash, &n);
    mbedtls_base64_encode(challenge, sizeof challenge, &n, hash, sizeof hash);
    for (char *p = (char *)challenge; *p; p++) {
        if (*p == '+') *p = '-';
        if (*p == '/') *p = '_';
        if (*p == '=') *p = 0;
    }
    strlcpy(out, "https://accounts.google.com/o/oauth2/v2/auth?response_type=code&access_type=offline&prompt=select_account%20consent", size);
    append_param(out, size, "&client_id=", settings.client_id);
    append_param(out, size, "&redirect_uri=", REDIRECT);
    append_param(out, size, "&scope=", SCOPE);
    append_param(out, size, "&state=", oauth_state);
    append_param(out, size, "&code_challenge_method=S256&code_challenge=", (char *)challenge);
}

// Copies one query parameter out of a URL, still percent-encoded
static bool query_param(const char *url, const char *name, char *out, size_t size)
{
    size_t n = strlen(name);
    for (const char *p = strchr(url, '?'); p; p = strchr(p, '&')) {
        p++;
        if (strncmp(p, name, n) != 0 || p[n] != '=') continue;
        size_t len = strcspn(p + n + 1, "&# \r\n");
        if (len >= size) return false;
        memcpy(out, p + n + 1, len);
        out[len] = 0;
        return true;
    }
    return false;
}

static void on_primary(void *ctx, json_stream_t *js, json_event_t ev, const char *v)
{
    if (ev == JSON_VALUE && json_path_is(js, "id")) strlcpy(ctx, v, sizeof settings.accounts[0].email);
}

// The id of an account's main calendar is its address. Leaves email empty on failure.
static void fetch_email(const char *token, char *email)
{
    char buf[128], *auth = malloc(TOKEN_LEN + 8);
    json_stream_t js;
    json_stream_init(&js, buf, sizeof buf, on_primary, email);
    snprintf(auth, TOKEN_LEN + 8, "Bearer %s", token);
    esp_http_client_handle_t c = http_open(API_URL "/calendars/primary?fields=id");
    esp_http_client_set_header(c, "Authorization", auth);
    if (http_run(c, &js) != 200) email[0] = 0;
    esp_http_client_cleanup(c);
    free(auth);
}

// Signing in to a known account again renews it, anything else takes the next free place
static bool save_account(const char *email, const char *refresh_token)
{
    int n = settings_account_count(), i = 0;
    while (i < n && !(email[0] && strcmp(settings.accounts[i].email, email) == 0)) i++;
    if (i >= MAX_ACCOUNTS) return false;
    account_t *a = &settings.accounts[i];
    strlcpy(a->email, email, sizeof a->email);
    strlcpy(a->refresh_token, refresh_token, sizeof a->refresh_token);
    a->signed_out = 0;
    settings_save();
    forget_tokens();
    return true;
}

bool google_finish_sign_in(const char *url, char *error, size_t error_size)
{
    char code[512], state[32];
    if (query_param(url, "error", code, sizeof code)) {
        strlcpy(error, "Google says access was denied. Please sign in again.", error_size);
        return false;
    }
    if (!query_param(url, "code", code, sizeof code) || !query_param(url, "state", state, sizeof state)) {
        strlcpy(error, "That address has no sign-in code. Copy all of it, starting with http://localhost", error_size);
        return false;
    }
    if (!oauth_state[0] || strcmp(state, oauth_state) != 0) {
        strlcpy(error, "That address is from an earlier attempt. Please sign in again.", error_size);
        return false;
    }
    token_reply_t *r = calloc(1, sizeof *r);
    char *params = calloc(1, URL_LEN);
    // the code is passed on as it came, already encoded
    snprintf(params, URL_LEN, "&grant_type=authorization_code&code=%s&code_verifier=%s", code, pkce_verifier);
    append_param(params, URL_LEN, "&redirect_uri=", REDIRECT);
    int status = request_token(r, params);
    bool ok = status == 200 && r->refresh[0] && r->has_scope;
    if (ok) {
        char email[sizeof settings.accounts[0].email] = "";
        oauth_state[0] = 0;
        fetch_email(r->access, email);
        ok = save_account(email, r->refresh);
        if (!ok) snprintf(error, error_size, "There's room for %d accounts. Remove one first.", MAX_ACCOUNTS);
    }
    else if (status < 0) {
        strlcpy(error, "The calendar couldn't reach Google. Check your internet connection.", error_size);
    }
    else if (status == 200 && !r->has_scope) {
        strlcpy(error, "Calendar access wasn't ticked. Sign in again and allow it.", error_size);
    }
    else {
        snprintf(error, error_size, "Google refused: %s %s", r->error, r->detail);
    }
    free(params);
    free(r);
    return ok;
}

// ---------------------------------------------------------------- calendar

typedef struct {
    esp_http_client_handle_t http;
    char url[URL_LEN], auth[TOKEN_LEN + 8], page[GCAL_PAGE_TOKEN_LEN];
    gcal_parser_t parser;
    gcal_calendar_t calendars[GCAL_MAX_CALENDARS];
} fetch_t;

static void append_time(char *url, const char *name, int32_t day)
{
    char s[24];
    struct tm tm;
    time_t t = cal_epoch(day, 0);
    strftime(s, sizeof s, "%Y-%m-%dT%H:%M:%SZ", gmtime_r(&t, &tm));
    append_param(url, URL_LEN, name, s);
}

static int get(fetch_t *f)
{
    if (f->page[0]) append_param(f->url, URL_LEN, "&pageToken=", f->page);
    esp_http_client_set_url(f->http, f->url);
    int status = http_run(f->http, &f->parser.js);
    strlcpy(f->page, f->parser.next_page, sizeof f->page);
    return status;
}

static int fetch_calendar_list(fetch_t *f)
{
    int status;
    do {
        strlcpy(f->url, API_URL "/users/me/calendarList?maxResults=100&fields=nextPageToken,items(id,summary,summaryOverride,backgroundColor,selected,primary)", URL_LEN);
        gcal_parse_calendars_begin(&f->parser, f->calendars);
        status = get(f);
    } while (status == 200 && f->page[0]);
    return status;
}

static int fetch_events(fetch_t *f, const gcal_calendar_t *cal, int index, int32_t from_day, int32_t to_day)
{
    int status;
    f->parser.first_event = cal_store.count;
    f->parser.label_count = 0;
    do {
        strlcpy(f->url, API_URL "/calendars/", URL_LEN);
        append_encoded(f->url, URL_LEN, cal->id);
        strlcat(f->url, "/events?singleEvents=true&orderBy=startTime&maxResults=250&maxAttendees=1"
                        "&fields=nextPageToken,items(summary,colorId,eventLabelId,eventType,start(date,dateTime),end(date,dateTime),"
                        "attendees(self,responseStatus))", URL_LEN);
        append_time(f->url, "&timeMin=", from_day);
        append_time(f->url, "&timeMax=", to_day);
        gcal_parse_events_begin(&f->parser, index);
        status = get(f);
    } while (status == 200 && f->page[0] && !cal_store.truncated);
    f->page[0] = 0;
    // labels replaced event colors in 2026; their colors are listed in the calendar itself
    if (status == 200 && f->parser.label_count) {
        strlcpy(f->url, API_URL "/calendars/", URL_LEN);
        append_encoded(f->url, URL_LEN, cal->id);
        strlcat(f->url, "?fields=labelProperties(eventLabels(id,backgroundColor))", URL_LEN);
        gcal_parse_labels_begin(&f->parser);
        status = get(f);
        ESP_LOGI(TAG, "calendar %d: %lu labelled events, label list status %d", index, (unsigned long)f->parser.label_count, status);
    }
    return status;
}

static uint32_t hash(const char *s) { return esp_rom_crc32_le(0, (const uint8_t *)s, strlen(s)) | 1; } // never CAL_ALL

// Adds one account's calendars and their events to cal_store. Returns an HTTP status, -1 = no connection.
static int fetch_account(fetch_t *f, int i, int32_t from_day, int32_t to_day)
{
    account_t *account = &settings.accounts[i];
    snprintf(f->auth, sizeof f->auth, "Bearer %s", tokens[i]);
    esp_http_client_set_header(f->http, "Authorization", f->auth);
    f->page[0] = 0;
    f->parser.calendar_count = 0;
    f->parser.email[0] = 0;
    int status = fetch_calendar_list(f);
    if (status != 200) return status;
    if (f->parser.email[0] && strcmp(account->email, f->parser.email) != 0) {
        strlcpy(account->email, f->parser.email, sizeof account->email);
        settings_save();
    }
    int slot = cal_store.account_count++;
    cal_store.accounts[slot].id = hash(account->email) ^ CAL_ACCOUNT_BIT;
    cal_copy_text(cal_store.accounts[slot].name, CAL_NAME_LEN, account->email);

    for (int k = 0; k < f->parser.calendar_count && status == 200; k++) {
        const gcal_calendar_t *c = &f->calendars[k];
        uint32_t id = hash(c->id), n = 0;
        while (n < cal_store.calendar_count && cal_store.calendars[n].id != id) n++;
        if (n >= CAL_MAX_CALENDARS) break;
        cal_calendar_t *out = &cal_store.calendars[n];
        out->accounts |= 1 << slot;
        if (n < cal_store.calendar_count) continue; // shared between accounts: events are already there
        cal_store.calendar_count++;
        out->id = id;
        out->color = c->color;
        if (strcmp(c->id, account->email) == 0) cal_store.accounts[slot].color = c->color; // shown in its main calendar's color
        cal_copy_text(out->name, sizeof out->name, c->name);
        status = fetch_events(f, c, n, from_day, to_day);
        // one calendar that can't be read shouldn't hide the others
        if (status == 403 || status == 404) {
            ESP_LOGW(TAG, "skipped a calendar, status %d", status);
            status = 200;
        }
    }
    if (status == 401) cache[i].token[0] = 0;
    return status;
}

google_result_t google_fetch(int32_t from_day, int32_t to_day)
{
    fetch_t *f = calloc(1, sizeof *f);
    int status = 200;
    bool signed_out = false;
    cal_store_reset(from_day, to_day);
    f->http = http_open(API_URL);
    for (int i = 0; i < settings_account_count() && status == 200; i++) {
        if (tokens[i]) {
            status = fetch_account(f, i, from_day, to_day);
        }
        else {
            signed_out = true;
        }
    }
    ESP_LOGI(TAG, "status %d, %lu accounts, %lu calendars, %lu events%s, lowest free heap %lu", status,
             (unsigned long)cal_store.account_count, (unsigned long)cal_store.calendar_count, (unsigned long)cal_store.count,
             cal_store.truncated ? " (truncated)" : "", (unsigned long)esp_get_minimum_free_heap_size());
    esp_http_client_cleanup(f->http);
    free(f);
    cal_store_sort();
    if (status == 200) return signed_out ? GOOGLE_SIGNED_OUT : GOOGLE_OK;
    return status < 0 ? GOOGLE_NO_NETWORK : GOOGLE_ERROR;
}
