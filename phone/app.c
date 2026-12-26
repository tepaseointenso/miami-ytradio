// Miami YTRadio on the iFruit phone (a FruitBasket app, FruitBasket/docs/apps.md). It only controls the radio payload
// (installed by the same installer as its own FruitBasket package, phone/radio.json) over the radio's web API on
// 127.0.0.1:9201: it never touches the game, opens no Internet connection and keeps no fixed game addresses.
// One worker thread does every request (radio.c), so app_tick() never waits on the network; another gets the list
// rows' covers. The lists scroll a row at a time: the app holds a window of the queue (RADIO_QUEUE_WINDOW songs) and
// a cache of covers, so a step down shows at once.
#include "phone.h"
#include "app_gen.h"
#include "radio.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum command { NONE, PREVIOUS, NEXT, TOGGLE, VOLUME_DOWN, VOLUME_UP, SHUFFLE, LIKE,
               QUEUE_TRACK, STATION_SONG, Q_UP, Q_DOWN, Q_REMOVE, ENDLESS, NOTIFY, LOGIN, LOGOUT,
               LIBRARY_LOAD, LIBRARY_PLAY, LOAD_URL, PLAYLIST_PLAY };
enum { VOLUME_STEP = 5 };
enum { PAGE_PLAYER, PAGE_QUEUE, PAGE_LIBRARY, PAGE_SETTINGS, PAGE_PLAYLIST };
enum { INPUT_SEARCH = 1, INPUT_PODCASTS = 2 };

// ---- shared with the worker (lock) ----
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t work = PTHREAD_COND_INITIALIZER, songs_work = PTHREAD_COND_INITIALIZER;   // (songs_work: songs_worker's)
static struct radio_status last;
static struct radio_queue last_queue;
static bool online, refresh, busy, command_failed, queue_ready;
static enum command pending;
static int pending_index, queue_offset = -1;
static enum radio_library_kind library_kind = LIB_HOME, library_shown = LIB_HOME;   // asked for, on screen
// the queue's first song on screen (-1: the one playing), a step waiting for its songs (+1 down, -1 up), the Explore
// button lit (LIB_*)
static int queue_view = -1, scroll_pending, library_chip = LIB_HOME;
static struct radio_library library;
static bool library_ready, library_loading, library_want, add_next;   // (want: a load waiting for the command running, app_tick)
static struct radio_library_item chosen;
// the playlist view (Explore): its playlist, its songs (asked for with songs_want), the first one on screen, the one
// with the selector; a song to start it at (PLAYLIST_PLAY: "" = its first) and the order (-1: as it is)
static bool detail, songs_want, songs_ready, songs_loading;
static struct radio_library_item detail_item;
static struct radio_library songs;
static int songs_offset, songs_cursor = -1, play_shuffle = -1;
static char play_track[160];
// GTA stations: a line of covers per game; the first game on screen and, per game, its first station on screen
#define MAX_GAMES 16
static int shelf_top, shelf_off[MAX_GAMES], last_tile = -1;
// the covers' column: the selector only goes from line to line, Left / Right move this (EV_TILE; layout.py's cover_grid)
static int tile_col;
// the selector's way back after phone_list_focus: from this row, until when. The game can report a row twice for one
// press ("list row 1 focused" x 2): the second one moved the list again
static int moved_from = -1;
static double moved_until;
static double app_left = -1e9;   // when the app's screen went away (the card stays a while)
#define CARD_STAYS_S 60
static char query[601], url_input[601];
static unsigned char cover_bc7[65536];
static unsigned cover_version, cover_sent;

// ---- the list rows' covers (lock): render() says what each row wants, thumb_worker() gets it from the radio ----
static const int ROW_PIC[RADIO_QUEUE_ROWS] = { PIC_ROW0, PIC_ROW1, PIC_ROW2, PIC_ROW3, PIC_ROW4, PIC_ROW5, PIC_ROW6, PIC_ROW7, PIC_ROW8 };
static char thumb_want[RADIO_QUEUE_ROWS][700];   // the radio's query for the row's cover ("": none)
static char thumb_have[RADIO_QUEUE_ROWS][700];   // what thumb_bc7 holds
static unsigned char thumb_bc7[RADIO_QUEUE_ROWS][16384];
static bool thumb_plain[RADIO_QUEUE_ROWS];       // show the app's own note picture instead
static unsigned thumb_version[RADIO_QUEUE_ROWS], thumb_sent[RADIO_QUEUE_ROWS];
#define THUMB_CACHE 36                           // covers already made (a step of the list moves them a row)
static struct { char key[700]; bool none; unsigned used; unsigned char bc7[16384]; } thumb_cache[THUMB_CACHE];
static unsigned thumb_clock;
static int thumb_find(const char *key) {         // (lock held)
    for (int i = 0; i < THUMB_CACHE; i++) if (*thumb_cache[i].key && !strcmp(thumb_cache[i].key, key)) return i;
    return -1;
}
static void thumb_keep(const char *key, bool none, const unsigned char *bc7) {   // (lock held)
    int k = thumb_find(key);
    if (k < 0) { k = 0; for (int i = 1; i < THUMB_CACHE; i++) if (thumb_cache[i].used < thumb_cache[k].used) k = i; }
    snprintf(thumb_cache[k].key, sizeof thumb_cache[k].key, "%s", key);
    thumb_cache[k].none = none; thumb_cache[k].used = ++thumb_clock;
    if (!none) memcpy(thumb_cache[k].bc7, bc7, 16384);
}

// ---- the app's own (the phone thread) ----
static bool worker_ready;
static double next_poll;
static int row_now = -1;   // the row or tile the selector is on (-1: on a button)
static int page_now, library_offset, library_cursor = -1, input_kind, queue_selected = -1, lang = -1, last_page_rows = -1;

static bool g_es;
static const char *tr(const char *en, const char *es) { return g_es ? es : en; }

static char shown_text[10][256];
static void set_text(int i, const char *s) {         // only what changed goes to the phone
    if (!s || !*s) s = " ";
    if (!strncmp(shown_text[i], s, sizeof shown_text[i] - 1)) return;
    snprintf(shown_text[i], sizeof shown_text[i], "%s", s);
    phone_text(i, s);
}

static bool send_command(enum command command, int index, const struct radio_status *status) {
    switch (command) {
    case PREVIOUS: return radio_action("prev", 0);
    case NEXT: return radio_action("next", 0);
    case TOGGLE: return radio_action(status->stopped || status->paused ? "resume" : "pause", 0);
    case VOLUME_DOWN: return radio_action("volume", status->volume >= VOLUME_STEP ? status->volume - VOLUME_STEP : 0);
    case VOLUME_UP:
        return radio_action("volume", status->volume <= RADIO_VOLUME_MAX - VOLUME_STEP ? status->volume + VOLUME_STEP
                                                                                       : RADIO_VOLUME_MAX);
    case SHUFFLE: return radio_action("shuffle", -1);
    case LIKE: return radio_action("like", 0);
    case QUEUE_TRACK: return radio_action("play", index);
    case STATION_SONG: return radio_action("stsong", index);
    case Q_UP: return radio_action("up", index);
    case Q_DOWN: return radio_action("down", index);
    case Q_REMOVE: return radio_action("remove", index);
    case ENDLESS: return radio_action("endless", !status->endless);
    case NOTIFY: return radio_action("notify", !status->notify);
    case LOGIN: return radio_account(true);
    case LOGOUT: return radio_account(false);
    default: return false;
    }
}

static void *radio_worker(void *unused) {
    (void)unused;
    static unsigned char rgba[65536], bc7[65536];
    unsigned cover_have = 0;
    pthread_mutex_lock(&lock);
    for (;;) {
        while (!refresh && pending == NONE) pthread_cond_wait(&work, &lock);
        enum command command = pending;
        struct radio_library_item playlist = detail_item;
        char track[160];
        snprintf(track, sizeof track, "%s", play_track);
        int order = play_shuffle;
        struct radio_status status = last;
        int index = pending_index, offset = queue_offset;
        char search[601], url[601];
        snprintf(search, sizeof search, "%s", query);
        snprintf(url, sizeof url, "%s", url_input);
        enum radio_library_kind kind = library_kind;
        struct radio_library_item item = chosen;
        bool next = add_next;
        refresh = false;
        pending = NONE;
        pthread_mutex_unlock(&lock);

        static struct radio_queue queue;
        memset(&queue, 0, sizeof queue);
        struct radio_library results = {0};
        bool ok = true;
        if (command == LIBRARY_LOAD) {
            ok = radio_library_get(kind, search, &results);
            if (kind == LIB_HOME && (!ok || !results.count)) {   // signed out (or nothing): the GTA stations instead
                radio_library_free(&results);
                ok = radio_library_get(kind = LIB_STATIONS, "", &results);
            }
        }
        else if (command == LIBRARY_PLAY) ok = radio_library_play(&item, next);
        else if (command == PLAYLIST_PLAY) ok = radio_playlist_play(&playlist, track, order);
        else if (command == LOAD_URL) ok = radio_load_url(url);
        else if (command != NONE) ok = send_command(command, index, &status);
        bool available = radio_status_get(&status, &queue, offset);
        bool new_cover = available && status.cover != cover_have;
        bool have_cover = new_cover && radio_cover_get(rgba);
        if (have_cover) radio_art_encode(rgba, bc7);
        if (new_cover) cover_have = status.cover;   // none (a station without a picture): the app's own stays

        pthread_mutex_lock(&lock);
        if (command == LIBRARY_LOAD) {
            radio_library_free(&library);
            library = results;
            library_ready = ok;
            library_loading = library_want;   // (another list was picked meanwhile: that one is next)
            if (kind == LIB_STATIONS && library_chip == LIB_HOME) library_chip = LIB_STATIONS;   // (the fallback: its button lit)
            library_shown = kind;
        }
        online = available;
        if (available) {
            last = status;
            if (offset == queue_offset) { last_queue = queue; queue_offset = queue.offset; queue_ready = true; }
        }
        if (have_cover) { memcpy(cover_bc7, bc7, sizeof bc7); cover_version++; }
        if (command != NONE) { busy = false; command_failed = !ok; }
        if (command != NONE && command != LIBRARY_LOAD) refresh = true;   // what changed, shown at once
    }
    return NULL;
}

// A playlist's songs, on a thread of their own: a long one takes the radio half a minute, and on radio_worker the player
// stood still meanwhile (the song before, "Preparing audio") and no button worked (PS5 2026-12-26)
static void *songs_worker(void *unused) {
    (void)unused;
    pthread_mutex_lock(&lock);
    for (;;) {
        while (!songs_want) pthread_cond_wait(&songs_work, &lock);
        songs_want = false;
        char id[sizeof detail_item.id];
        snprintf(id, sizeof id, "%s", detail_item.id);
        pthread_mutex_unlock(&lock);
        struct radio_library found = {0};
        bool ok = radio_playlist_get(id, &found);
        pthread_mutex_lock(&lock);
        if (detail && !strcmp(detail_item.id, id)) {   // (still that playlist's view, or opened again meanwhile)
            radio_library_free(&songs);
            songs = found;
            songs_ready = ok;
            songs_loading = songs_want = false;
        } else radio_library_free(&found);
    }
    return NULL;
}

static void *thumb_worker(void *unused) {
    (void)unused;
    static unsigned char rgba[65536], bc7[16384];
    for (;;) {
        bool waiting = false;
        for (int i = 0; i < RADIO_QUEUE_ROWS; i++) {
            char want[700];
            pthread_mutex_lock(&lock);
            bool same = !strcmp(thumb_want[i], thumb_have[i]);
            snprintf(want, sizeof want, "%s", thumb_want[i]);
            pthread_mutex_unlock(&lock);
            if (same) continue;
            int got = *want ? radio_thumb_get(want, rgba) : -1;
            if (got == 0) { waiting = true; continue; }   // the radio is downloading it
            if (got == 1) radio_thumb_encode(rgba, bc7);
            pthread_mutex_lock(&lock);
            thumb_keep(want, got != 1, bc7);
            if (!strcmp(thumb_want[i], want)) {
                snprintf(thumb_have[i], sizeof thumb_have[i], "%s", want);
                if (got == 1) memcpy(thumb_bc7[i], bc7, sizeof bc7);
                thumb_plain[i] = got != 1;
                thumb_version[i]++;
            }
            pthread_mutex_unlock(&lock);
        }
        usleep(waiting ? 400000 : 150000);
    }
    return NULL;
}
static bool video_id(const char *id) {
    size_t n = strlen(id);
    if (n != 11) return false;
    for (size_t i = 0; i < n; i++) {
        char c = id[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
    }
    return true;
}
// row i's cover comes from a video id, else from a picture's address (lock held)
static void thumb_set(int i, const char *id, const char *cover) {
    char want[700] = "";
    if (id && !strcmp(id, "qr")) snprintf(want, sizeof want, "qr");   // (the settings page's QR code)
    else if (id && video_id(id)) snprintf(want, sizeof want, "v=%s", id);
    else if (cover && !strncmp(cover, "https://", 8)) {
        static const char hex[] = "0123456789ABCDEF";
        size_t o = 2; memcpy(want, "u=", 2);
        for (const unsigned char *c = (const unsigned char *)cover; *c && o + 4 < sizeof want; c++) {
            if ((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || strchr("-._~", *c)) want[o++] = (char)*c;
            else { want[o++] = '%'; want[o++] = hex[*c >> 4]; want[o++] = hex[*c & 15]; }
        }
        want[o] = 0;
    }
    if (!strcmp(thumb_want[i], want)) return;
    snprintf(thumb_want[i], sizeof thumb_want[i], "%s", want);
    int k = *want ? thumb_find(want) : -1;
    if (k >= 0 && thumb_cache[k].none && !strcmp(want, "qr")) k = -1;   // (no address yet: ask again)
    if (k >= 0) {                                 // made before: at once
        snprintf(thumb_have[i], sizeof thumb_have[i], "%s", want);
        thumb_plain[i] = thumb_cache[k].none;
        if (!thumb_cache[k].none) memcpy(thumb_bc7[i], thumb_cache[k].bc7, 16384);
        thumb_cache[k].used = ++thumb_clock;
    } else { *thumb_have[i] = 0; thumb_plain[i] = true; }   // the note until its cover is here
    thumb_version[i]++;
}

static void wake(void) { refresh = true; pthread_cond_signal(&work); }   // (lock held)
static bool submit(enum command command, int index) {
    pthread_mutex_lock(&lock);
    bool go = !busy && (online || command == LIBRARY_LOAD);
    if (go) {
        pending = command; pending_index = index; busy = true; command_failed = false;
        pthread_cond_signal(&work);
    }
    pthread_mutex_unlock(&lock);
    return go;
}

static const char *library_title(enum radio_library_kind kind) {
    switch (kind) {
    case LIB_HOME: return tr("Suggested for you", "Sugerencias para ti");
    case LIB_PLAYLISTS: return tr("Your playlists", "Tus playlists");
    case LIB_SEARCH: return tr("Songs", "Canciones");
    case LIB_PODCASTS: return "Podcasts";
    case LIB_HISTORY: return tr("Recently played", "Escuchado hace poco");
    default: return tr("GTA stations", "Emisoras de GTA");
    }
}

// the list's counter: "3 of 29" for the row with the selector, "29 in all" before one has it
static void position(char *line, size_t size, int cursor, int total) {
    if (total <= 0) snprintf(line, size, " ");
    else if (cursor >= 0 && cursor < total) snprintf(line, size, tr("%d of %d", "%d de %d"), cursor + 1, total);
    else snprintf(line, size, tr("%d in all", "%d en total"), total);
}

// Explore shows collections (playlists, suggestions, podcasts, GTA stations) as a grid of covers (3 x 3, a line at a
// time when it moves), songs as a list; the GTA stations as a line per game
static bool tiles_kind(enum radio_library_kind k) { return k == LIB_HOME || k == LIB_PLAYLISTS || k == LIB_PODCASTS || k == LIB_STATIONS; }
enum { LIST_ROWS = 7, COLS = 3, GRID = 9 };   // (layout.py: LIST_ROWS, NCOLS, NGRID)
static bool grid_shown(void) { return page_now == PAGE_LIBRARY && tiles_kind(library_shown); }   // (lock held)
static bool shelves_shown(void) { return grid_shown() && library_shown == LIB_STATIONS && library_ready; }
// the games in the station list (in order): their first station and how many (lock held)
static int games(int first[MAX_GAMES], int count[MAX_GAMES]) {
    int n = 0;
    for (int i = 0; i < library.count; i++) {
        if (n && !strcmp(library.items[i].artist, library.items[first[n - 1]].artist)) { count[n - 1]++; continue; }
        if (n == MAX_GAMES) break;
        first[n] = i; count[n] = 1; n++;
    }
    return n;
}
// the station on tile i of the shelves (-1: none) (lock held)
static int shelf_item(int tile) {
    int first[MAX_GAMES], count[MAX_GAMES], n = games(first, count), g = shelf_top + tile / COLS, k;
    if (g >= n) return -1;
    k = shelf_off[g] + tile % COLS;
    return k < count[g] ? first[g] + k : -1;
}

// the grid's selected tile: its icon + RING_ON draws its white ring (layout.py's tiles; the game's own focus never
// marks them, PS5 2026-12-16). Only on Explore's grid: the list's icons have no such values
enum { RING_ON = 16 };
#define RING(i) (last_tile == (i) ? RING_ON : 0)
static void render(void) {
    pthread_mutex_lock(&lock);
    struct radio_status status = last;
    int chip = library_chip;
    bool available = online, failed = command_failed;
    if (cover_sent != cover_version && phone_picture(PIC_COVER, cover_bc7, sizeof cover_bc7) == 0) cover_sent = cover_version;
    char line[512];
    int rows = 0, tiles = grid_shown();
    if (page_now == PAGE_PLAYLIST) {               // a playlist's songs
        int total = songs_ready ? songs.count : 0;
        if (songs_offset > total - LIST_ROWS) songs_offset = total > LIST_ROWS ? total - LIST_ROWS : 0;
        rows = total - songs_offset > LIST_ROWS ? LIST_ROWS : total - songs_offset;
        for (int i = 0; i < rows; i++) {
            const struct radio_library_item *item = &songs.items[songs_offset + i];
            thumb_set(i, item->id, NULL);
            phone_list_row(0, i, i + 1, item->title, item->artist);
        }
        thumb_set(GRID - 1, NULL, detail_item.cover);   // (the view's cover: the last tile's picture, free here)
        set_text(6, detail_item.title);
        bool podcast = library_shown == LIB_PODCASTS;
        if (songs_loading) snprintf(line, sizeof line, "%s", tr("Loading…", "Cargando…"));
        else if (!songs_ready || !total) snprintf(line, sizeof line, "%s", *songs.error ? songs.error : tr("Nothing to play here", "Aquí no hay nada que poner"));
        else if (songs_cursor >= 0 && songs_cursor < total) snprintf(line, sizeof line, tr("%s · %d of %d", "%s · %d de %d"), podcast ? "Podcast" : "Playlist", songs_cursor + 1, total);
        else snprintf(line, sizeof line, podcast ? tr("Podcast · %d episodes", "Podcast · %d episodios") : tr("Playlist · %d songs", "Playlist · %d canciones"), total);
        set_text(7, line);
    } else if (page_now == PAGE_LIBRARY) {
        int total = library_ready ? library.count : 0;
        if (shelves_shown()) {                    // a line per game: its name and how many, then 3 of its stations
            int first[MAX_GAMES], count[MAX_GAMES], n = games(first, count);
            if (shelf_top > n - 3) shelf_top = n > 3 ? n - 3 : 0;
            for (int r = 0; r < 3; r++) {
                int g = shelf_top + r;
                if (g >= n) continue;
                if (shelf_off[g] > count[g] - COLS) shelf_off[g] = count[g] > COLS ? count[g] - COLS : 0;
                for (int c = 0; c < COLS; c++) {
                    int i = r * COLS + c, k = shelf_item(i);
                    if (k < 0) { phone_list_row(0, i, 0, "", ""); continue; }
                    thumb_set(i, library.items[k].id, NULL);
                    phone_list_row(0, i, i + 1 + RING(i), library.items[k].title, library.items[k].artist);
                }
                rows = (r + 1) * COLS;
            }
        } else {
            int vis = tiles ? GRID : LIST_ROWS;
            if (tiles) {                          // whole lines: the last one may be short
                int lines = (total + COLS - 1) / COLS, top = lines > 3 ? (lines - 3) * COLS : 0;
                if (library_offset > top) library_offset = top;
                library_offset -= library_offset % COLS;
            } else if (library_offset > total - vis) library_offset = total > vis ? total - vis : 0;
            rows = total - library_offset > vis ? vis : total - library_offset;
            for (int i = 0; i < rows; i++) {
                const struct radio_library_item *item = &library.items[library_offset + i];
                thumb_set(i, item->playlist ? NULL : item->id, item->cover);
                phone_list_row(0, i, i + 1 + (tiles ? RING(i) : 0), item->title, item->artist);   // (icon i + 1: row i's cover)
            }
        }
        if (library_loading) snprintf(line, sizeof line, "%s", tr("Loading…", "Cargando…"));
        else if (*library.error) snprintf(line, sizeof line, "%s", library.error);
        else if (library_ready && library_shown == LIB_SEARCH && *query) snprintf(line, sizeof line, "%s: %s", library_title(LIB_SEARCH), query);
        else if (library_ready) snprintf(line, sizeof line, "%s", library_title(library_shown));
        else *line = 0;
        char count[300];                          // the title and the counter in one text: "For you · 3 of 34"
        position(count, sizeof count, library_cursor, total);
        if (shelves_shown() && !library_loading) {   // the GTA stations: the selected line's game, "GTA IV · 3 of 19"
            int first[MAX_GAMES], n_in[MAX_GAMES], n = games(first, n_in), g = shelf_top + (last_tile >= 0 ? last_tile / COLS : 0);
            if (g < n) {
                int k = library_cursor >= first[g] && library_cursor < first[g] + n_in[g] ? library_cursor - first[g] : -1;
                if (k >= 0) snprintf(count, sizeof count, tr("%s · %d of %d", "%s · %d de %d"), library.items[first[g]].artist, k + 1, n_in[g]);
                else snprintf(count, sizeof count, tr("%s · %d stations", "%s · %d emisoras"), library.items[first[g]].artist, n_in[g]);
            }
        }
        if (*line && *count != ' ') { size_t n = strlen(line); snprintf(line + n, sizeof line - n, "  ·  %s", count); }
        set_text(6, line);
    } else if (page_now == PAGE_QUEUE) {
        struct radio_queue *q = &last_queue;
        int end = q->offset + q->count;
        if (available && queue_ready) {
            if (queue_view < 0) queue_view = q->current >= 0 ? q->current : q->offset;   // the song playing on top
            if (queue_view > q->total - RADIO_QUEUE_ROWS) queue_view = q->total - RADIO_QUEUE_ROWS;
            if (queue_view < 0) queue_view = 0;
            if (scroll_pending > 0 && queue_view + RADIO_QUEUE_ROWS < end) { queue_view++; phone_list_focus(0, RADIO_QUEUE_ROWS - 2); }
            if (scroll_pending < 0 && queue_view > q->offset) { queue_view--; phone_list_focus(0, 1); }
            if (scroll_pending && (queue_view >= q->offset && queue_view + RADIO_QUEUE_ROWS <= end)) scroll_pending = 0;
            // the window keeps a few songs past both edges of the screen: ask for the next one in time
            bool low = queue_view + RADIO_QUEUE_ROWS + 6 > end && end < q->total, high = queue_view - 6 < q->offset && q->offset > 0;
            int want = queue_view - (RADIO_QUEUE_WINDOW - RADIO_QUEUE_ROWS) / 2;
            if (want < 0) want = 0;
            if ((low || high || queue_view < q->offset) && want != q->offset && queue_offset == q->offset) { queue_offset = want; wake(); }
            for (int i = 0; i < RADIO_QUEUE_ROWS; i++) {
                int a = queue_view + i;
                if (a < q->offset || a >= end || a >= q->total) break;
                const struct radio_queue_item *it = &q->rows[a - q->offset];
                thumb_set(i, it->id, NULL);
                char sub[260];
                if (a == q->current) snprintf(sub, sizeof sub, "%s · %s", tr("Now playing", "Sonando"), it->artist);
                else snprintf(sub, sizeof sub, "%s", it->artist);
                phone_list_row(0, i, i + 1, it->title, sub);
                rows++;
            }
        }
        position(line, sizeof line, rows ? queue_selected : -1, available && queue_ready ? q->total : 0);
        set_text(6, line);
        set_text(7, q->station ? tr("The station's songs: Cross jumps to one", "Temas de la emisora: X salta a uno")
                               : tr("Cross plays it · or pick one to move it", "X lo pone · o elige uno para moverlo"));
    }
    if (page_now == PAGE_SETTINGS) thumb_set(0, "qr", NULL);   // (the first row's picture, not on this page)
    int flags = (online && !busy ? 1 : 0) | (add_next ? 2 : 0);
    for (int i = 0; i < RADIO_QUEUE_ROWS; i++)
        if (thumb_sent[i] != thumb_version[i] &&
            phone_picture(ROW_PIC[i], thumb_plain[i] ? NULL : thumb_bc7[i], 16384) == 0)   // (NULL: its own picture again)
            thumb_sent[i] = thumb_version[i];
    pthread_mutex_unlock(&lock);
    if (page_now == PAGE_QUEUE || page_now == PAGE_LIBRARY || page_now == PAGE_PLAYLIST) {
        if (rows != last_page_rows) phone_list_count(0, rows);
        last_page_rows = rows;
    }

    phone_require(0, available);
    if (available && (int)status.spanish != lang) {   // the radio's language: the phone follows it
        lang = status.spanish;
        g_es = status.spanish;
        phone_variant(lang);
    }

    const char *message = status.state;
    if (!available) message = tr("The radio isn't running: turn it on in FruitBasket or send miami-ytradio.elf",
                                 "La radio no está en marcha: actívala en FruitBasket o envía miami-ytradio.elf");
    else if (!strcmp(status.net, "dns")) message = tr("A DNS blocklist stops YouTube: see the README (\"Nothing loads\")",
                                                       "Una lista de bloqueo DNS frena YouTube: mira el README («No carga nada»)");
    else if (!strcmp(status.net, "offline")) message = tr("No Internet connection", "Sin conexión a Internet");
    else if (failed) message = tr("That didn't work, try again", "No se pudo, prueba otra vez");
    else if (*status.error) message = status.error;
    else if (status.stopped) message = tr("Stopped", "Detenida");
    else if (status.paused) message = tr("Paused", "En pausa");
    set_text(4, message);
    set_text(0, available && *status.title ? status.title : "Miami YTRadio");
    set_text(1, available ? status.artist : "");
    set_text(3, available ? status.name : "");
    set_text(5, !available || status.paused || status.stopped ? tr("Play", "Reproducir") : tr("Pause", "Pausar"));
    // texts 6 and 7 change with the page: FruitBasket keeps texts 8 and 9 (and ints 5, 6) in a game model it sometimes
    // can't make for a whole game session (phoned.log "PhoneExt2 handle entry not live"), so nothing needed lives there
    if (page_now == PAGE_SETTINGS) {
        if (status.signed_in) snprintf(line, sizeof line, "%s", tr("Connected", "Conectada"));
        else if (*status.account_code) snprintf(line, sizeof line, "%s: %s  ·  %s", status.account_state, status.account_url, status.account_code);
        else snprintf(line, sizeof line, "%s", *status.account_state ? status.account_state : tr("Not connected", "Sin conectar"));
        set_text(6, available ? line : "–");
        if (*status.ip) snprintf(line, sizeof line, "http://%s:9201", status.ip);
        else snprintf(line, sizeof line, "%s", tr("The console has no network address yet", "La consola aún no tiene dirección de red"));
        set_text(7, available ? line : "–");
    }
    int duration = available ? status.duration : 0, pos = status.pos <= duration ? status.pos : duration;
    if (duration > 0) snprintf(line, sizeof line, "%d:%02d / %d:%02d", pos / 60, pos % 60, duration / 60, duration % 60);
    set_text(2, duration > 0 ? line : "–:––");
    if (page_now == PAGE_PLAYER) {
        snprintf(line, sizeof line, "%d %%", status.volume);
        set_text(6, available ? line : "–");
    }

    bool track = available && status.has_track;
    // the home screen's card: while the station is heard (a car, headphones) or the app was just used, not on every phone
    // opened on foot as if something played
    bool card = track && !status.stopped && (status.heard || phone_shown() == 1 || phone_now() - app_left < CARD_STAYS_S);
    phone_card_show(card);
    phone_card_hotkey(card);
    phone_int(0, pos * 1000);                     // (milliseconds: the page shows them as m:ss)
    phone_int(1, duration * 1000);
    phone_int(2, (track && !status.paused && !status.stopped ? 1 : 0) | (available && status.shuffle ? 2 : 0) |
                 (available && status.endless ? 4 : 0) | (available && status.notify ? 8 : 0) | (track ? 16 : 0) |
                 (chip + 1) << 5 | (tiles ? 256 : 0));   // bits 5..7: Explore's lit button (LIB_* + 1); 8: its tiles
    phone_int(4, flags);                          // bits: 1 the radio answers, 2 "Play next" (int 3 is the SDK's)
    phone_int(5, RADIO_VOLUME_MAX);               // the volume bar: int 6 of int 5
    phone_int(6, available ? status.volume : 0);
}

void app_init(void) {
    pthread_t thread;
    worker_ready = pthread_create(&thread, NULL, radio_worker, NULL) == 0;
    if (worker_ready) pthread_detach(thread);
    if (worker_ready && pthread_create(&thread, NULL, songs_worker, NULL) == 0) pthread_detach(thread);
    if (worker_ready && pthread_create(&thread, NULL, thumb_worker, NULL) == 0) pthread_detach(thread);
    else phone_log("could not start the radio worker");
    add_next = phone_pref_int("addnext", 0) != 0;   // (Settings: "Play next")
    render();
}

static void library_start(void);
void app_tick(double now) {
    if (!worker_ready) return;
    library_start();
    if (now >= next_poll) {
        pthread_mutex_lock(&lock);
        if (!busy) wake();
        pthread_mutex_unlock(&lock);
        next_poll = now + (phone_shown() == 0 ? 2.0 : 1.0);
    }
    render();
}

// Explore's load, once the command running is done (a song just picked in the queue takes a moment: Explore opened then
// stayed empty, PS5 2026-12-26)
static void library_start(void) {
    pthread_mutex_lock(&lock);
    if (library_want && !busy) {
        library_want = false;
        pending = LIBRARY_LOAD; pending_index = 0; busy = true; command_failed = false;
        pthread_cond_signal(&work);
    }
    pthread_mutex_unlock(&lock);
}
static void library_load(enum radio_library_kind kind) {
    pthread_mutex_lock(&lock);
    library_kind = kind; library_chip = kind; library_ready = false; library_loading = true; library_offset = 0; library_cursor = -1;
    detail = false; shelf_top = 0; memset(shelf_off, 0, sizeof shelf_off); last_tile = -1; tile_col = 0;
    library_want = true;
    pthread_mutex_unlock(&lock);
    library_start();
}

// The covers' selector to a tile (lock held, library_ready): from another line it keeps its column and an edge line with
// more past it moves the grid; along a line of GTA stations an edge with more past it moves that game's stations. It may
// end on another tile than asked: last_tile
static void tile_to(int tile) {
    int r = tile / COLS, c = tile % COLS;
    bool along = last_tile >= 0 && last_tile / COLS == r;
    if (shelves_shown()) {
        int first[MAX_GAMES], count[MAX_GAMES], n = games(first, count), g = shelf_top + r;
        if (along && g < n) {
            if (c == COLS - 1 && shelf_off[g] + COLS < count[g]) { shelf_off[g]++; c--; }
            else if (c == 0 && shelf_off[g] > 0) { shelf_off[g]--; c++; }
            tile_col = c;
        } else {
            if (r == 2 && shelf_top + 3 < n) { shelf_top++; r = 1; }
            else if (r == 0 && shelf_top > 0) { shelf_top--; r = 1; }
            g = shelf_top + r;
            if (g < n) {                          // not on an edge with more stations past it: Left / Right couldn't go on
                if (c == COLS - 1 && shelf_off[g] + COLS < count[g]) c = 1;
                if (c == 0 && shelf_off[g] > 0) c = 1;
                if (c >= count[g]) c = count[g] - 1;
            }
        }
        last_tile = r * COLS + c;
        library_cursor = shelf_item(last_tile);
    } else {
        if (along) tile_col = c;
        else if (r == 2 && library_offset + GRID < library.count) { library_offset += COLS; r = 1; }
        else if (r == 0 && library_offset > 0) { library_offset -= COLS; r = 1; }
        int end = library.count - library_offset - 1;
        last_tile = r * COLS + c;
        if (last_tile > end) last_tile = end;     // (a short last line)
        library_cursor = library_offset + last_tile;
    }
    row_now = last_tile;
}

void app_event(int ev) {
    if (ev == PHONE_EV_CARD_PREV) ev = EV_PREV;
    if (ev == PHONE_EV_CARD_PLAYPAUSE) ev = EV_TOGGLE;
    if (ev == PHONE_EV_CARD_NEXT) ev = EV_NEXT;

    if (ev == PHONE_EV_SHOWN) { next_poll = 0; return; }
    if (ev == PHONE_EV_HIDDEN) { app_left = phone_now(); return; }
    if (ev >= PHONE_EV_PAGE(0) && ev <= PHONE_EV_PAGE(PAGE_PLAYLIST)) {
        page_now = ev - PHONE_EV_PAGE(0);
        last_page_rows = -1;
        pthread_mutex_lock(&lock);
        if (page_now == PAGE_QUEUE) { queue_offset = -1; queue_ready = false; queue_selected = -1; queue_view = -1; scroll_pending = 0; wake(); }
        bool first = page_now == PAGE_LIBRARY && !library_ready && !library_loading && library_kind == LIB_HOME;
        library_cursor = -1;
        row_now = last_tile = moved_from = -1;    // (the selector starts on a button: no tile keeps its ring)
        if (page_now != PAGE_PLAYLIST) detail = false;
        pthread_mutex_unlock(&lock);
        if (first) library_load(LIB_HOME);   // Explore opens on the suggestions
        next_poll = 0;
        return;
    }
    if (PHONE_EV_IS_ROW_FOCUS(ev)) {   // the selector on an edge row (tile): the list (grid) moves, the selector back
        int row = PHONE_EV_ROW_OF(ev), focus = -1;
        if (row == moved_from && phone_now() < moved_until) return;   // the same press again, the selector is on its way
        moved_from = -1;
        pthread_mutex_lock(&lock);
        if (grid_shown()) {                       // a row is a line of covers
            bool to = library_ready && row < GRID / COLS && !(last_tile >= 0 && last_tile / COLS == row);   // (else: back from phone_list_focus)
            if (to) tile_to(row * COLS + tile_col);
            int line = last_tile / COLS;
            pthread_mutex_unlock(&lock);
            if (!to) return;
            if (line != row) { moved_from = row; moved_until = phone_now() + 0.4; phone_list_focus(0, line); }
            render();
            return;
        }
        pthread_mutex_unlock(&lock);
        pthread_mutex_lock(&lock);
        if (page_now == PAGE_QUEUE && queue_ready && queue_view >= 0) {
            const int LAST = RADIO_QUEUE_ROWS - 1;
            int end = last_queue.offset + last_queue.count;
            if (row == LAST && queue_view + RADIO_QUEUE_ROWS < last_queue.total) {
                if (queue_view + RADIO_QUEUE_ROWS < end) { queue_view++; focus = LAST - 1; } else scroll_pending = 1;
            } else if (row == 0 && queue_view > 0) {
                if (queue_view > last_queue.offset) { queue_view--; focus = 1; } else scroll_pending = -1;
            }
            queue_selected = queue_view + (focus >= 0 ? focus : row);
        } else if (page_now == PAGE_PLAYLIST && songs_ready) {
            const int LAST = LIST_ROWS - 1;
            if (row == LAST && songs_offset + LAST + 1 < songs.count) { songs_offset++; focus = LAST - 1; }
            else if (row == 0 && songs_offset > 0) { songs_offset--; focus = 1; }
            songs_cursor = songs_offset + (focus >= 0 ? focus : row);
        } else if (page_now == PAGE_LIBRARY && library_ready) {
            const int LAST = LIST_ROWS - 1;
            if (row == LAST && library_offset + LAST + 1 < library.count) { library_offset++; focus = LAST - 1; }
            else if (row == 0 && library_offset > 0) { library_offset--; focus = 1; }
            library_cursor = library_offset + (focus >= 0 ? focus : row);
        }
        row_now = focus >= 0 ? focus : row;
        pthread_mutex_unlock(&lock);
        if (focus >= 0) { moved_from = row; moved_until = phone_now() + 0.4; phone_list_focus(0, focus); render(); }
        return;
    }
    if (PHONE_EV_IS_ROW(ev)) {
        int row = PHONE_EV_ROW_OF(ev);
        pthread_mutex_lock(&lock);
        if (grid_shown()) row = last_tile >= 0 && row == last_tile / COLS ? last_tile : -1;   // (a line: its cover with the ring)
        if (row < 0 || row != row_now) { pthread_mutex_unlock(&lock); return; }   // a row left half focused (layout.py OFF_ROWS)
        if (page_now == PAGE_PLAYLIST) {   // a song of the playlist: the playlist from there
            int i = songs_offset + row;
            bool valid = songs_ready && i < songs.count;
            if (valid) { snprintf(play_track, sizeof play_track, "%s", songs.items[i].id); play_shuffle = -1; }
            pthread_mutex_unlock(&lock);
            if (valid) submit(PLAYLIST_PLAY, 0);
            return;
        }
        if (page_now == PAGE_LIBRARY) {
            int i = shelves_shown() ? shelf_item(row) : library_offset + row;
            bool valid = library_ready && i >= 0 && i < library.count, open = valid && library.items[i].playlist;
            if (valid) chosen = library.items[i];
            if (open) {                           // a playlist (podcast): its songs, the view at once, the list when it comes
                detail_item = chosen; detail = true; songs_want = true; songs_loading = true; songs_ready = false;
                radio_library_free(&songs); songs_offset = 0; songs_cursor = -1;
                pthread_cond_signal(&songs_work);
            }
            pthread_mutex_unlock(&lock);
            if (open) phone_page(PAGE_PLAYLIST);
            else if (valid) submit(LIBRARY_PLAY, 0);
            return;
        }
        int index = queue_view + row;
        bool valid = page_now == PAGE_QUEUE && queue_ready && queue_view >= 0 && index >= last_queue.offset &&
                     index < last_queue.offset + last_queue.count;
        bool station = last_queue.station;
        pthread_mutex_unlock(&lock);
        if (valid) submit(station ? STATION_SONG : QUEUE_TRACK, index);
        return;
    }
    if (ev == PHONE_EV_TEXT) {   // the search bar takes words (songs) or a YouTube / YouTube Music link (plays it)
        char result[PHONE_TEXT_MAX * 3 + 1];
        if (phone_text_input_result(result, sizeof result) != PHONE_TEXT_OK || !*result) return;
        bool link = strstr(result, "youtu") || strstr(result, "list=") || !strncmp(result, "http", 4);
        if (input_kind == INPUT_SEARCH && link) {
            pthread_mutex_lock(&lock);
            snprintf(url_input, sizeof url_input, "%s", result);
            pthread_mutex_unlock(&lock);
            submit(LOAD_URL, 0);
        } else {
            pthread_mutex_lock(&lock);
            snprintf(query, sizeof query, "%s", result);
            pthread_mutex_unlock(&lock);
            library_load(input_kind == INPUT_PODCASTS ? LIB_PODCASTS : LIB_SEARCH);
        }
        return;
    }

    switch (ev) {
    case EV_PREV: submit(PREVIOUS, 0); return;
    case EV_NEXT: submit(NEXT, 0); return;
    case EV_TOGGLE: submit(TOGGLE, 0); return;
    case EV_VOLUME | PHONE_EV_LEFT: submit(VOLUME_DOWN, 0); return;
    case EV_VOLUME: submit(VOLUME_UP, 0); return;
    case EV_SHUFFLE: submit(SHUFFLE, 0); return;
    case EV_LIKE: submit(LIKE, 0); return;
    case EV_ENDLESS: submit(ENDLESS, 0); return;
    case EV_NOTIFY: submit(NOTIFY, 0); return;
    case EV_LOGIN: submit(LOGIN, 0); return;
    case EV_LOGOUT: submit(LOGOUT, 0); return;
    case EV_QUEUE_UP: case EV_QUEUE_DOWN: case EV_QUEUE_REMOVE: {
        pthread_mutex_lock(&lock);
        bool valid = queue_selected >= 0 && queue_ready && !last_queue.station && queue_selected < last_queue.total;
        int index = queue_selected;
        pthread_mutex_unlock(&lock);
        if (!valid) { phone_toast("Miami YTRadio", tr("Pick a song in the list first", "Elige antes un tema de la lista")); return; }
        if (ev == EV_QUEUE_UP && index > 0) queue_selected--;
        if (ev == EV_QUEUE_DOWN) queue_selected++;
        submit(ev == EV_QUEUE_UP ? Q_UP : ev == EV_QUEUE_DOWN ? Q_DOWN : Q_REMOVE, index);
        return;
    }
    case EV_QUEUE_NOW:
        pthread_mutex_lock(&lock);
        queue_offset = -1; queue_ready = false; queue_view = -1; scroll_pending = 0; wake();
        pthread_mutex_unlock(&lock);
        phone_list_focus(0, 0);
        return;
    case EV_OFF_ROWS: {                           // the selector left the rows for a button
        bool ring = last_tile >= 0;
        row_now = last_tile = moved_from = -1;
        if (ring) render();
        return;
    }
    case EV_TILE: case EV_TILE | PHONE_EV_LEFT: {   // Left / Right on a line of covers; at its ends the selector stays
        int step = ev == EV_TILE ? 1 : -1;
        pthread_mutex_lock(&lock);
        int to = last_tile + step;
        bool valid = grid_shown() && library_ready && last_tile >= 0 && to >= 0 && to / COLS == last_tile / COLS &&
                     (shelves_shown() ? shelf_item(to) >= 0 : library_offset + to < library.count);
        if (valid) tile_to(to);
        pthread_mutex_unlock(&lock);
        if (valid) render();
        return;
    }
    case EV_HOME: library_load(LIB_HOME); return;
    case EV_PLAYLISTS: library_load(LIB_PLAYLISTS); return;
    case EV_STATIONS: library_load(LIB_STATIONS); return;
    case EV_HISTORY: library_load(LIB_HISTORY); return;
    case EV_SEARCH: case EV_PODCASTS:
        input_kind = ev == EV_PODCASTS ? INPUT_PODCASTS : INPUT_SEARCH;
        phone_text_input(ev == EV_PODCASTS ? tr("Search podcasts", "Buscar podcasts")
                                           : tr("Search songs or paste a link", "Busca canciones o pega un enlace"), "", 250);
        return;
    case EV_BACK: phone_page(PAGE_LIBRARY); return;   // (Circle does the same: layout.py's parents)
    case EV_PLAY_ALL: case EV_SHUFFLE_ALL:
        pthread_mutex_lock(&lock);
        *play_track = 0; play_shuffle = ev == EV_SHUFFLE_ALL;
        pthread_mutex_unlock(&lock);
        submit(PLAYLIST_PLAY, 0);
        return;
    case EV_ADDNEXT:
        pthread_mutex_lock(&lock);
        add_next = !add_next;
        bool on = add_next;
        pthread_mutex_unlock(&lock);
        phone_pref_set_int("addnext", on);
        phone_pref_save();
        return;
    }
}
