#include "json_stream.h"

#include <string.h>

enum { S_IDLE, S_STRING, S_ESCAPE, S_HEX, S_LITERAL };

void json_stream_init(json_stream_t *js, char *buf, size_t buf_size, json_cb_t cb, void *ctx)
{
    memset(js, 0, sizeof *js);
    js->buf = buf;
    js->buf_size = buf_size;
    js->cb = cb;
    js->ctx = ctx;
    js->depth = -1;
}

static void put(json_stream_t *js, char c)
{
    if (js->len + 1 < js->buf_size) js->buf[js->len++] = c;
}

static void put_utf8(json_stream_t *js, uint32_t c)
{
    if (c < 0x80) {
        put(js, c);
    }
    else if (c < 0x800) {
        put(js, 0xC0 | c >> 6);
        put(js, 0x80 | (c & 0x3F));
    }
    else if (c < 0x10000) {
        put(js, 0xE0 | c >> 12);
        put(js, 0x80 | (c >> 6 & 0x3F));
        put(js, 0x80 | (c & 0x3F));
    }
    else {
        put(js, 0xF0 | c >> 18);
        put(js, 0x80 | (c >> 12 & 0x3F));
        put(js, 0x80 | (c >> 6 & 0x3F));
        put(js, 0x80 | (c & 0x3F));
    }
}

// A finished string or literal is either an object key or a value
static void finish_token(json_stream_t *js, bool is_string)
{
    js->buf[js->len] = 0;
    js->state = S_IDLE;
    bool in_range = js->depth >= 0 && js->depth < JSON_DEPTH;
    if (is_string && js->expect_key) {
        if (in_range) {
            strncpy(js->keys[js->depth], js->buf, JSON_KEY_LEN - 1);
            js->keys[js->depth][JSON_KEY_LEN - 1] = 0;
        }
        js->expect_key = false;
    }
    else if (in_range) {
        js->cb(js->ctx, js, JSON_VALUE, js->buf);
    }
}

static void structure(json_stream_t *js, char c)
{
    switch (c) {
    case '{':
    case '[':
        if (c == '{' && js->depth < JSON_DEPTH) js->cb(js->ctx, js, JSON_OBJECT_BEGIN, NULL);
        js->depth++;
        if (js->depth < JSON_DEPTH) {
            js->is_array[js->depth] = c == '[';
            js->keys[js->depth][0] = 0;
        }
        js->expect_key = c == '{';
        break;
    case '}':
    case ']':
        if (js->depth >= 0) js->depth--;
        js->expect_key = false;
        if (c == '}' && js->depth < JSON_DEPTH) js->cb(js->ctx, js, JSON_OBJECT_END, NULL);
        break;
    case ',':
        js->expect_key = js->depth >= 0 && js->depth < JSON_DEPTH && !js->is_array[js->depth];
        break;
    }
}

static void hex_digit(json_stream_t *js, char c)
{
    int v = c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10;
    js->code = js->code << 4 | (v & 0xF);
    if (--js->hex_left) return;
    js->state = S_STRING;
    if (js->code >= 0xD800 && js->code < 0xDC00) {
        js->high_surrogate = js->code; // first half of a pair, wait for the second
        return;
    }
    if (js->code >= 0xDC00 && js->code < 0xE000) {
        js->code = 0x10000 + ((js->high_surrogate & 0x3FF) << 10) + (js->code & 0x3FF);
    }
    put_utf8(js, js->code);
}

void json_stream_feed(json_stream_t *js, const char *data, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        char c = data[i];
        switch (js->state) {
        case S_STRING:
            if (c == '"') {
                finish_token(js, true);
            }
            else if (c == '\\') {
                js->state = S_ESCAPE;
            }
            else {
                put(js, c);
            }
            break;
        case S_ESCAPE:
            js->state = S_STRING;
            if (c == 'u') {
                js->state = S_HEX;
                js->hex_left = 4;
                js->code = 0;
            }
            else if (strchr("bfnrt", c)) {
                put(js, ' '); // line breaks and tabs don't matter on a calendar
            }
            else {
                put(js, c);
            }
            break;
        case S_HEX:
            hex_digit(js, c);
            break;
        case S_LITERAL:
            if (!strchr(",]} \t\r\n", c)) {
                put(js, c);
                break;
            }
            finish_token(js, false);
            structure(js, c);
            break;
        default:
            if (c == '"') {
                js->state = S_STRING;
                js->len = 0;
            }
            else if (strchr("{}[],", c)) {
                structure(js, c);
            }
            else if (!strchr(": \t\r\n", c)) {
                js->state = S_LITERAL;
                js->len = 0;
                put(js, c);
            }
        }
    }
}

bool json_path_is(const json_stream_t *js, const char *path)
{
    // walk the object levels and match one path segment for each
    for (int d = 0; d <= js->depth && d < JSON_DEPTH; d++) {
        if (js->is_array[d]) continue;
        size_t n = strlen(js->keys[d]);
        if (strncmp(path, js->keys[d], n) != 0) return false;
        path += n;
        if (*path == '.') {
            path++;
        }
        else if (*path) {
            return false;
        }
        else {
            // path used up: only a match if no object levels remain
            for (int k = d + 1; k <= js->depth && k < JSON_DEPTH; k++) {
                if (!js->is_array[k]) return false;
            }
            return true;
        }
    }
    return false;
}
