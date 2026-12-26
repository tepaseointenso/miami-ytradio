#pragma once

#include <stdbool.h>

#define MIAMI_WEB_URL "http://127.0.0.1:9201/"
#define RADIO_VOLUME_MAX 200
#define RADIO_QUEUE_ROWS 9     // the most rows on screen (the queue's; Explore's 3 x 3 covers): one cover picture each (FruitBasket lends an app 12 pictures)
#define RADIO_QUEUE_WINDOW 32  // the queue songs the app holds around them, so scrolling needs no request each row

struct radio_status {
    char id[160];
    char name[256];           // the playlist or station playing
    char account_state[192], account_code[32], account_url[160];
    bool signed_in;
    char ip[48];              // the console's address on the network ("": none)
    char net[16];             // "dns" (a blocklist stops YouTube), "offline" or ""
    char error[256];
    unsigned cover;           // changes when GET /api/phone/cover has a new picture
    bool endless, notify, podcast;
    char title[384];
    char artist[256];
    char state[192];
    int pos;
    int duration;
    int volume;
    bool spanish;
    bool paused;
    bool stopped;
    bool shuffle;
    bool has_track;
    bool heard;               // a car or headphones in the game are tuned to the station
};

struct radio_queue_item {
    char id[64];              // where its cover comes from (a GTA station's songs: the station)
    char title[224];
    char artist[192];
};

struct radio_queue {
    struct radio_queue_item rows[RADIO_QUEUE_WINDOW];   // songs offset .. offset + count - 1
    int count;
    int total;
    int offset;
    int current;
    bool station;
};

bool radio_status_get(struct radio_status *status, struct radio_queue *queue, int offset);
bool radio_action(const char *action, int value);

#define RADIO_LIBRARY_MAX 2000
struct radio_library_item {
    char id[160];
    char title[224];
    char artist[192];
    char cover[600];
    bool playlist;
};
struct radio_library {
    struct radio_library_item *items;
    int count;
    char error[256];
};
enum radio_library_kind { LIB_HOME, LIB_PLAYLISTS, LIB_SEARCH, LIB_PODCASTS, LIB_HISTORY, LIB_STATIONS };   // HOME: suggestions
bool radio_library_get(enum radio_library_kind kind, const char *query, struct radio_library *out);
void radio_library_free(struct radio_library *library);
bool radio_library_play(const struct radio_library_item *item, bool next);
bool radio_account(bool login);
bool radio_load_url(const char *url);
// a playlist's (or podcast's) songs, up to 1000 (the phone's playlist view)
bool radio_playlist_get(const char *list, struct radio_library *out);
// plays the playlist from song track ("" or NULL: from its start); shuffle 0 / 1 sets the order first, -1 leaves it
bool radio_playlist_play(const struct radio_library_item *playlist, const char *track, int shuffle);

bool radio_cover_get(unsigned char rgba[65536]);                    // 128 x 128 RGBA, the radio's wheel picture
void radio_art_encode(const unsigned char *rgba, unsigned char out[65536]);   // -> the 256 x 256 BC7 cover
// GET /api/phone/thumb?<query> (v=<video id> or u=<picture url>): a list row's cover, 128 x 128 RGBA.
// 1: here it is, 0: the radio is still getting it (ask again), -1: there is none
int radio_thumb_get(const char *query, unsigned char rgba[65536]);
void radio_thumb_encode(const unsigned char *rgba, unsigned char out[16384]);  // -> a 128 x 128 BC7 row picture
