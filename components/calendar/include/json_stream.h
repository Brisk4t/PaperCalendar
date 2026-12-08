// Streaming JSON reader: feed it chunks of any size, it never holds the whole document.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define JSON_DEPTH 8
#define JSON_KEY_LEN 24

typedef enum { JSON_VALUE, JSON_OBJECT_BEGIN, JSON_OBJECT_END } json_event_t;

typedef struct json_stream json_stream_t;
// value is the string / number / literal text for JSON_VALUE, otherwise NULL
typedef void (*json_cb_t)(void *ctx, json_stream_t *js, json_event_t ev, const char *value);

struct json_stream {
    json_cb_t cb;
    void *ctx;
    char *buf; // holds one value; longer ones are cut short
    size_t buf_size, len;
    char keys[JSON_DEPTH][JSON_KEY_LEN];
    uint8_t is_array[JSON_DEPTH];
    int depth;
    uint8_t state, hex_left;
    bool expect_key;
    uint32_t code, high_surrogate;
};

void json_stream_init(json_stream_t *js, char *buf, size_t buf_size, json_cb_t cb, void *ctx);
void json_stream_feed(json_stream_t *js, const char *data, size_t n);
// Compares the current position with e.g. "items.start.dateTime" (array levels don't count)
bool json_path_is(const json_stream_t *js, const char *path);
