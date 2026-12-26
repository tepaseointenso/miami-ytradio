#include "radio.h"
#include "yyjson.h"
#include "stations_gen.h"

#include <arpa/inet.h>
#include <limits.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#define RADIO_PORT 9201
// The status API includes the queue. Keep a bound for large playlists.
#define MAX_RESPONSE (2 * 1024 * 1024)

static bool send_request(int fd, const char *request) {
    size_t remaining = strlen(request);
    while (remaining) {
        ssize_t sent = send(fd, request, remaining, MSG_NOSIGNAL);
        if (sent <= 0) return false;
        request += sent;
        remaining -= (size_t)sent;
    }
    return true;
}

static size_t response_length;   // of the last read_response (the cover is binary)
static char *read_response(int fd) {
    char chunk[4096];
    char *response = NULL;
    size_t length = 0;
    size_t capacity = 0;
    for (;;) {
        ssize_t count = recv(fd, chunk, sizeof chunk, 0);
        if (count == 0) break;
        if (count < 0 || (size_t)count > MAX_RESPONSE - length) goto fail;
        size_t needed = length + (size_t)count + 1;
        if (needed > capacity) {
            size_t next = capacity ? capacity * 2 : sizeof chunk + 1;
            if (next < needed) next = needed;
            if (next > MAX_RESPONSE + 1) next = MAX_RESPONSE + 1;
            char *expanded = realloc(response, next);
            if (!expanded) goto fail;
            response = expanded;
            capacity = next;
        }
        memcpy(response + length, chunk, (size_t)count);
        length += (size_t)count;
        response[length] = '\0';
    }
    if (response) { response_length = length; return response; }
fail:
    free(response);
    return NULL;
}

// wait: seconds the radio may take (2 for what it knows; its YouTube look-ups take longer)
static yyjson_doc *request_json_wait(const char *request, int wait) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return NULL;

    struct timeval timeout = {.tv_sec = wait};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout);
    struct sockaddr_in addr = {
        .sin_family = AF_INET, .sin_port = htons(RADIO_PORT),
        .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
    };
    char *response = NULL;
    if (connect(fd, (struct sockaddr *)&addr, sizeof addr) == 0 && send_request(fd, request))
        response = read_response(fd);
    close(fd);
    if (!response) return NULL;
    char *body = strstr(response, "\r\n\r\n");
    yyjson_doc *doc = NULL;
    if (body && strncmp(response, "HTTP/1.1 200 ", 13) == 0) {
        body += 4;
        doc = yyjson_read(body, strlen(body), 0);
    }
    free(response);
    return doc;
}
static yyjson_doc *request_json(const char *request) { return request_json_wait(request, 2); }

static const char *get_text(yyjson_val *obj, const char *key) {
    const char *text = yyjson_get_str(yyjson_obj_get(obj, key));
    return text ? text : "";
}

static int get_number(yyjson_val *obj, const char *key, int max) {
    int64_t value = yyjson_get_sint(yyjson_obj_get(obj, key));
    return value < 0 ? 0 : value > max ? max : (int)value;
}

static void copy_text(char *out, size_t size, const char *text) {
    size_t length = strlen(text);
    if (length >= size) {
        length = size - 1;
        while (length && ((unsigned char)text[length] & 0xc0) == 0x80) length--;
    }
    for (size_t i = 0; i < length; i++) {
        unsigned char c = (unsigned char)text[i];
        out[i] = (c < 32 || c == '~') ? ' ' : text[i];
    }
    out[length] = '\0';
}

static void read_queue(struct radio_queue *out, yyjson_val *q) {
    yyjson_val *rows = yyjson_obj_get(q, "rows");
    out->station = yyjson_get_bool(yyjson_obj_get(q, "station"));
    out->total = get_number(q, "total", INT_MAX);
    int64_t current = yyjson_get_sint(yyjson_obj_get(q, "cur"));
    out->current = current >= 0 && current < out->total ? (int)current : -1;
    out->offset = get_number(q, "off", INT_MAX);
    size_t n = yyjson_arr_size(rows);
    out->count = n < RADIO_QUEUE_WINDOW ? (int)n : RADIO_QUEUE_WINDOW;
    for (int row = 0; row < out->count; row++) {
        yyjson_val *item = yyjson_arr_get(rows, (size_t)row);
        copy_text(out->rows[row].id, sizeof out->rows[row].id, get_text(item, "id"));
        copy_text(out->rows[row].title, sizeof out->rows[row].title, get_text(item, "title"));
        copy_text(out->rows[row].artist, sizeof out->rows[row].artist, get_text(item, "artist"));
    }
}

// GET /api/phone (vi-ytm 2.1): what plays, the settings and one page of the queue, a few KB.
bool radio_status_get(struct radio_status *status, struct radio_queue *page, int offset) {
    char request[160];
    snprintf(request, sizeof request, "GET /api/phone?off=%d&n=%d HTTP/1.1\r\nHost: 127.0.0.1:9201\r\nConnection: close\r\n\r\n",
             offset, RADIO_QUEUE_WINDOW);
    yyjson_doc *doc = request_json(request);
    yyjson_val *root = yyjson_doc_get_root(doc);
    if (!yyjson_is_bool(yyjson_obj_get(root, "paused"))) {
        yyjson_doc_free(doc);
        return false;
    }
    yyjson_val *account = yyjson_obj_get(root, "account");
    *status = (struct radio_status){
        .pos = get_number(root, "tpos", INT_MAX),
        .duration = get_number(root, "tlen", INT_MAX),
        .volume = get_number(root, "volume", RADIO_VOLUME_MAX),
        .spanish = strcmp(get_text(root, "lang"), "es") == 0,
        .paused = yyjson_get_bool(yyjson_obj_get(root, "paused")),
        .stopped = yyjson_get_bool(yyjson_obj_get(root, "stopped")),
        .shuffle = yyjson_get_bool(yyjson_obj_get(root, "shuffle")),
        .endless = yyjson_get_bool(yyjson_obj_get(root, "endless")),
        .notify = yyjson_get_bool(yyjson_obj_get(root, "notify")),
        .podcast = yyjson_get_bool(yyjson_obj_get(root, "podcast")),
        .has_track = yyjson_get_bool(yyjson_obj_get(root, "track")),
        .heard = yyjson_get_bool(yyjson_obj_get(root, "heard")),
        .signed_in = yyjson_get_bool(yyjson_obj_get(account, "signed_in")),
        .cover = (unsigned)yyjson_get_uint(yyjson_obj_get(root, "cover")),
    };
    copy_text(status->id, sizeof status->id, get_text(root, "id"));
    copy_text(status->title, sizeof status->title, get_text(root, "title"));
    copy_text(status->artist, sizeof status->artist, get_text(root, "artist"));
    copy_text(status->name, sizeof status->name, get_text(root, "name"));
    copy_text(status->state, sizeof status->state, get_text(root, "state"));
    copy_text(status->error, sizeof status->error, get_text(root, "error"));
    copy_text(status->net, sizeof status->net, get_text(root, "net"));
    copy_text(status->ip, sizeof status->ip, get_text(root, "ip"));
    copy_text(status->account_state, sizeof status->account_state, get_text(account, "state"));
    copy_text(status->account_code, sizeof status->account_code, get_text(account, "code"));
    copy_text(status->account_url, sizeof status->account_url, get_text(account, "url"));
    if (page) read_queue(page, yyjson_obj_get(root, "q"));
    yyjson_doc_free(doc);
    return true;
}

// A 128 x 128 RGBA picture from the radio: 1 got it, 0 HTTP 202 (not ready yet), -1 none (or no radio).
static int get_picture(const char *path, unsigned char rgba[65536]) {
    char request[900];
    if (snprintf(request, sizeof request, "GET %s HTTP/1.1\r\nHost: 127.0.0.1:9201\r\nConnection: close\r\n\r\n", path) >= (int)sizeof request) return -1;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct timeval timeout = {.tv_sec = 2};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout);
    struct sockaddr_in addr = {
        .sin_family = AF_INET, .sin_port = htons(RADIO_PORT), .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
    };
    char *response = NULL;
    if (connect(fd, (struct sockaddr *)&addr, sizeof addr) == 0 &&
        send_request(fd, request))
        response = read_response(fd);
    close(fd);
    int got = -1;
    if (response && strncmp(response, "HTTP/1.1 202 ", 13) == 0) got = 0;
    else if (response && strncmp(response, "HTTP/1.1 200 ", 13) == 0) {
        char *body = strstr(response, "\r\n\r\n");
        if (body && response_length - (size_t)(body + 4 - response) == 65536) {
            memcpy(rgba, body + 4, 65536);
            got = 1;
        }
    }
    free(response);
    return got;
}
// GET /api/phone/cover: the picture the radio put on its wheel icon. false: none (or no radio).
bool radio_cover_get(unsigned char rgba[65536]) { return get_picture("/api/phone/cover", rgba) == 1; }
int radio_thumb_get(const char *query, unsigned char rgba[65536]) {
    char path[800];
    if (!strcmp(query, "qr")) return get_picture("/api/phone/qr", rgba);   // the settings page's QR code
    if (snprintf(path, sizeof path, "/api/phone/thumb?%s", query) >= (int)sizeof path) return -1;
    return get_picture(path, rgba);
}

bool radio_action(const char *action, int value) {
    char body[80], request[320];
    int size = snprintf(body, sizeof body, "{\"action\":\"%s\",\"value\":%d}", action, value);
    if (size < 0 || size >= (int)sizeof body) return false;
    snprintf(request, sizeof request,
             "POST /api/action HTTP/1.1\r\nHost: 127.0.0.1:9201\r\nConnection: close\r\n"
             "X-VI-YTM: 1\r\nContent-Type: application/json\r\nContent-Length: %d\r\n\r\n%s",
             size, body);
    yyjson_doc *doc = request_json(request);
    bool ok = yyjson_get_bool(yyjson_obj_get(yyjson_doc_get_root(doc), "ok"));
    yyjson_doc_free(doc);
    return ok;
}

static yyjson_doc *get_json(const char *path) {   // (only the lists: YouTube answers through the radio)
    char request[2300];
    snprintf(request, sizeof request, "GET %s HTTP/1.1\r\nHost: 127.0.0.1:9201\r\nConnection: close\r\n\r\n", path);
    return request_json_wait(request, 25);
}

static bool post_json(const char *path, const char *body) {
    char request[4300];
    int n = snprintf(request, sizeof request,
        "POST %s HTTP/1.1\r\nHost: 127.0.0.1:9201\r\nConnection: close\r\n"
        "X-VI-YTM: 1\r\nContent-Type: application/json\r\nContent-Length: %zu\r\n\r\n%s",
        path, strlen(body), body);
    if (n < 0 || n >= (int)sizeof request) return false;
    yyjson_doc *doc = request_json(request);
    bool ok = yyjson_get_bool(yyjson_obj_get(yyjson_doc_get_root(doc), "ok"));
    yyjson_doc_free(doc);
    return ok;
}

static void encode_query(char *out, const char *input) {
    static const char hex[] = "0123456789ABCDEF";
    for (size_t i = 0; input[i] && i < 200; i++) {
        unsigned char c = (unsigned char)input[i];
        *out++ = '%'; *out++ = hex[c >> 4]; *out++ = hex[c & 15];
    }
    *out = 0;
}

bool radio_playlist_get(const char *list, struct radio_library *out) {
    *out = (struct radio_library){0};
    char path[300];
    if (snprintf(path, sizeof path, "/api/playlist?list=%s", list) >= (int)sizeof path) return false;
    char request[600];
    snprintf(request, sizeof request, "GET %s HTTP/1.1\r\nHost: 127.0.0.1:9201\r\nConnection: close\r\n\r\n", path);
    yyjson_doc *doc = request_json_wait(request, 40);   // (a long playlist comes page by page)
    yyjson_val *root = yyjson_doc_get_root(doc), *array = yyjson_obj_get(root, "songs");
    copy_text(out->error, sizeof out->error, get_text(root, "error"));
    if (!yyjson_is_arr(array)) { yyjson_doc_free(doc); return false; }
    size_t count = yyjson_arr_size(array);
    if (count > RADIO_LIBRARY_MAX) count = RADIO_LIBRARY_MAX;
    if (count) out->items = calloc(count, sizeof *out->items);
    if (count && !out->items) { yyjson_doc_free(doc); return false; }
    out->count = (int)count;
    for (size_t i = 0; i < count; i++) {
        yyjson_val *item = yyjson_arr_get(array, i);
        copy_text(out->items[i].id, sizeof out->items[i].id, get_text(item, "id"));
        copy_text(out->items[i].title, sizeof out->items[i].title, get_text(item, "title"));
        copy_text(out->items[i].artist, sizeof out->items[i].artist, get_text(item, "artist"));
    }
    yyjson_doc_free(doc);
    return true;
}

void radio_library_free(struct radio_library *library) {
    free(library->items);
    *library = (struct radio_library){0};
}

bool radio_library_get(enum radio_library_kind kind, const char *query, struct radio_library *out) {
    *out = (struct radio_library){0};
    if (kind == LIB_STATIONS) {
        out->count = sizeof PHONE_STATIONS / sizeof PHONE_STATIONS[0];
        out->items = calloc(out->count, sizeof *out->items);
        if (!out->items) return false;
        for (int i=0;i<out->count;i++) {
            copy_text(out->items[i].id,sizeof out->items[i].id,PHONE_STATIONS[i].id);
            copy_text(out->items[i].title,sizeof out->items[i].title,PHONE_STATIONS[i].title);
            copy_text(out->items[i].artist,sizeof out->items[i].artist,PHONE_STATIONS[i].artist);
        }
        return true;
    }
    char encoded[601], path[700];
    encode_query(encoded, query);
    const char *key = "playlists";
    if (kind == LIB_PLAYLISTS) snprintf(path, sizeof path, "/api/account/playlists");
    else if (kind == LIB_HOME) snprintf(path, sizeof path, "/api/account/home");
    else if (kind == LIB_HISTORY) { snprintf(path, sizeof path, "/api/status"); key = "history"; }
    else {
        key = kind == LIB_PODCASTS ? "podcasts" : "songs";
        snprintf(path, sizeof path, "/api/%s?q=%s", kind == LIB_PODCASTS ? "podcasts" : "search", encoded);
    }
    yyjson_doc *doc = get_json(path);
    yyjson_val *root = yyjson_doc_get_root(doc);
    yyjson_val *array = yyjson_obj_get(root, key);
    copy_text(out->error, sizeof out->error, get_text(root, "error"));
    if (!yyjson_is_arr(array)) { yyjson_doc_free(doc); return false; }
    size_t count = yyjson_arr_size(array);
    if (count > RADIO_LIBRARY_MAX) count = RADIO_LIBRARY_MAX;
    if (count) out->items = calloc(count, sizeof *out->items);
    if (count && !out->items) { yyjson_doc_free(doc); return false; }
    out->count = (int)count;
    for (size_t i = 0; i < count; i++) {
        yyjson_val *item = yyjson_arr_get(array, i);
        struct radio_library_item *row = &out->items[i];
        copy_text(row->id, sizeof row->id, get_text(item, "id"));
        copy_text(row->title, sizeof row->title, get_text(item, "title"));
        copy_text(row->artist, sizeof row->artist, get_text(item, "artist"));
        if (!*row->artist) copy_text(row->artist, sizeof row->artist, get_text(item, "subtitle"));
        copy_text(row->cover, sizeof row->cover, get_text(item, "thumb"));
        row->playlist = kind == LIB_PLAYLISTS || kind == LIB_HOME || kind == LIB_PODCASTS;
    }
    yyjson_doc_free(doc);
    return true;
}

bool radio_library_play(const struct radio_library_item *item, bool next) {
    yyjson_mut_doc *doc = yyjson_mut_doc_new(NULL);
    if (!doc) return false;
    yyjson_mut_val *obj = yyjson_mut_obj(doc);
    yyjson_mut_doc_set_root(doc, obj);
    char url[400];
    if (item->playlist) {
        snprintf(url, sizeof url, "https://music.youtube.com/playlist?list=%s", item->id);
        yyjson_mut_obj_add_str(doc, obj, "url", url);
        yyjson_mut_obj_add_str(doc, obj, "name", item->title);
        yyjson_mut_obj_add_str(doc, obj, "cover", item->cover);
    } else {
        yyjson_mut_obj_add_str(doc, obj, "id", item->id);
        yyjson_mut_obj_add_str(doc, obj, "title", item->title);
        yyjson_mut_obj_add_str(doc, obj, "artist", item->artist);
    }
    char *body = yyjson_mut_write(doc, 0, NULL);
    bool ok = body && post_json(item->playlist ? "/api/load" : next ? "/api/playnext" : "/api/playnow", body);
    free(body);
    yyjson_mut_doc_free(doc);
    return ok;
}

bool radio_playlist_play(const struct radio_library_item *playlist, const char *track, int shuffle) {
    if (shuffle >= 0 && !radio_action("shuffle", shuffle)) return false;
    yyjson_mut_doc *doc = yyjson_mut_doc_new(NULL);
    if (!doc) return false;
    yyjson_mut_val *obj = yyjson_mut_obj(doc);
    yyjson_mut_doc_set_root(doc, obj);
    char url[400];
    snprintf(url, sizeof url, "https://music.youtube.com/playlist?list=%s", playlist->id);
    yyjson_mut_obj_add_str(doc, obj, "url", url);
    yyjson_mut_obj_add_str(doc, obj, "name", playlist->title);
    yyjson_mut_obj_add_str(doc, obj, "cover", playlist->cover);
    if (track && *track) yyjson_mut_obj_add_str(doc, obj, "track", track);
    char *body = yyjson_mut_write(doc, 0, NULL);
    bool ok = body && post_json("/api/load", body);
    free(body);
    yyjson_mut_doc_free(doc);
    return ok;
}

bool radio_account(bool login) {
    return post_json(login ? "/api/account/login" : "/api/account/logout", "{}");
}

bool radio_load_url(const char *url) {
    yyjson_mut_doc *doc = yyjson_mut_doc_new(NULL);
    if (!doc) return false;
    yyjson_mut_val *obj = yyjson_mut_obj(doc);
    yyjson_mut_doc_set_root(doc, obj);
    yyjson_mut_obj_add_str(doc, obj, "url", url);
    char *body = yyjson_mut_write(doc, 0, NULL);
    bool ok = body && post_json("/api/load", body);
    free(body); yyjson_mut_doc_free(doc);
    return ok;
}
