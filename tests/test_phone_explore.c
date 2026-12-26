/* The phone app's Explore on FruitBasket's desktop phone, with a pretend radio that is slow to change the song: opened
   right after picking a song in the queue it must still load (PS5 2026-12-26: it stayed empty). See test_phone_explore.sh */
#include "phone_desktop.h"
#include "phone.h"
#include "app_gen.h"
#include "../phone/radio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static int loads, opened, played, card = -1;
static bool heard;
static volatile int slow_songs, polls, actions;   // slow_songs: ms a playlist's songs take
#undef phone_card_show
void test_card_show(int on) { card = on; }
static char asked[160], track[160];
bool radio_status_get(struct radio_status *s, struct radio_queue *q, int offset) {
    polls++; (void)offset; memset(s, 0, sizeof *s); s->has_track = true; s->heard = heard; strcpy(s->title, "Song"); s->duration = 200; s->volume = 100;
    q->total = q->count = 20; q->offset = 0; q->current = 0;
    for (int i = 0; i < 20; i++) snprintf(q->rows[i].title, sizeof q->rows[i].title, "Song %d", i);
    return true;
}
bool radio_action(const char *a, int v) { (void)v; actions++; if (!strcmp(a, "play")) usleep(700000); return true; }
bool radio_library_get(enum radio_library_kind k, const char *query, struct radio_library *o) {
    (void)query; loads++; int n = k == LIB_STATIONS ? 30 : k == LIB_PLAYLISTS ? 14 : k == LIB_HOME ? 30 : 12;
    o->items = calloc(n, sizeof *o->items); o->count = n;
    for (int i = 0; i < n; i++) { if (k == LIB_STATIONS) snprintf(o->items[i].artist, sizeof o->items[i].artist, "GTA %d", i / 6); snprintf(o->items[i].title, sizeof o->items[i].title, "K%d item %d", k, i); snprintf(o->items[i].id, 160, "id%d", i); o->items[i].playlist = true; }
    return true;
}
void radio_library_free(struct radio_library *l) { free(l->items); memset(l, 0, sizeof *l); }
bool radio_library_play(const struct radio_library_item *i, bool n) { (void)i; (void)n; return true; }
bool radio_account(bool l) { (void)l; return true; }
bool radio_load_url(const char *u) { (void)u; return true; }
bool radio_playlist_get(const char *l, struct radio_library *o) { snprintf(asked, sizeof asked, "%s", l); opened++; usleep(slow_songs * 1000); int n = loads; radio_library_get(9, l, o); loads = n; return true; }
bool radio_playlist_play(const struct radio_library_item *p, const char *t, int s) { (void)p; (void)s; played++; snprintf(track, sizeof track, "%s", t ? t : ""); return true; }
bool radio_cover_get(unsigned char *r) { (void)r; return false; }
void radio_art_encode(const unsigned char *r, unsigned char *o) { (void)r; (void)o; }
int radio_thumb_get(const char *q, unsigned char *r) { (void)q; (void)r; return -1; }
void radio_thumb_encode(const unsigned char *r, unsigned char *o) { (void)r; (void)o; }

void app_stop(void) {}   /* (the desktop phone calls it; the app has none) */
static int bad;
static void run(int ms) { for (int t = 0; t < ms; t += 50) { usleep(50000); desktop_advance(50); } }
static void check(int ok, const char *what) { printf("%s: %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static int shows(const char *kind) { const struct desktop_screen *s = desktop_screen(); return s->row_count == 9 && !strncmp(s->rows[0].title, kind, 2); }
static void press(int row) { desktop_event(PHONE_EV_ROW(row)); }
static int ring(void) { for (int i = 0; i < 9; i++) if (desktop_screen()->rows[i].icon > 16) return i; return -1; }
// the PS5's selector on the covers: Down / Up land on a line (the event comes `times` times), then the app may send it
// to another one; Left / Right are the app's own event. at_line: the line the selector is on (-1: a button)
static int at_line = -1;
static void line(int r, int times) {
    desktop_event(PHONE_EV_ROW_FOCUS(r));
    int at = desktop_screen()->row_focus;
    for (int i = 1; i < times; i++) desktop_event(PHONE_EV_ROW_FOCUS(r));
    at_line = r;
    if (at >= 0 && at != r) { at_line = at; desktop_event(PHONE_EV_ROW_FOCUS(at)); }
    run(100);
}
static void down(int times) { if (at_line < 2) line(at_line + 1, times); }
static void up(int times) { if (at_line > 0) line(at_line - 1, times); }
static void right(void) { desktop_event(EV_TILE); run(100); }
static void left(void) { desktop_event(EV_TILE | PHONE_EV_LEFT); run(100); }
static int on(int tile, const char *title) { const struct desktop_screen *s = desktop_screen(); if (ring() == tile && !strcmp(s->rows[tile].title, title)) return 1; printf("     (ring %d, \"%s\")\n", ring(), ring() < 0 ? "" : s->rows[ring()].title); return 0; }
static void moves(void) {
    desktop_event(EV_HOME); run(800); at_line = -1;                    // 30 covers
    down(1); check(on(0, "K0 item 0"), "the first Down marks the first cover");
    left(); check(on(0, "K0 item 0"), "Left at the start of a line: stays");
    right(); right(); check(on(2, "K0 item 2"), "Right goes along the line");
    right(); check(on(2, "K0 item 2"), "Right at its end: stays");
    down(2); check(on(5, "K0 item 5"), "Down keeps the column");
    down(2); check(on(5, "K0 item 8"), "Down again, reported twice: one line, same column");
    down(1); down(1); check(on(5, "K0 item 14"), "two quick Downs: two lines");
    left(); check(on(4, "K0 item 13"), "Left moves one cover");
    up(2); check(on(4, "K0 item 10"), "Up, reported twice: one line, same column");
    for (int i = 0; i < 12; i++) down(1);
    check(on(7, "K0 item 28"), "Down to the last line");
    for (int i = 0; i < 9; i++) up(1);
    check(on(1, "K0 item 1"), "and Up to the first");
    desktop_event(EV_OFF_ROWS); desktop_event(EV_TILE); run(100); check(ring() == -1, "Left / Right on a button move no cover");
    desktop_event(EV_PLAYLISTS); run(800); at_line = -1; down(1); left(); right(); right();   // 14 covers: the last line has two
    for (int i = 0; i < 5; i++) down(1);
    check(on(7, "K1 item 13"), "a short last line: its last cover");
    right(); check(on(7, "K1 item 13"), "Right at its end: stays");
    up(1); check(on(5, "K1 item 11"), "Up from it: the column again");
    desktop_event(EV_STATIONS); run(800); at_line = -1;                // 5 games of 6 stations
    down(1); check(on(0, "K5 item 0"), "stations: the first one");
    left(); check(on(0, "K5 item 0"), "Left at the first station: stays");
    down(1); right(); right(); check(on(4, "K5 item 8"), "Right moves along the game");
    down(2); check(on(4, "K5 item 13"), "Down past the edge, reported twice: the next game");
    up(1); up(1); check(on(1, "K5 item 1"), "Up to the first game");
    down(1); check(on(4, "K5 item 8"), "Down to a line moved along: where it was, not on its edge");
    left(); check(on(4, "K5 item 7"), "Left goes back along the game");
    for (int i = 0; i < 7; i++) right();
    check(on(5, "K5 item 11"), "Right to the game's last station, and stays");
}
static void card_checks(void) {
    desktop_phone(1, 1, 0); heard = false; run(3000); check(card == 1, "the card stays after using the app");
    for (int i = 0; i < 5; i++) desktop_advance(15000); run(500);
    check(card == 0, "on foot, nothing heard: no card");
    heard = true; for (int i = 0; i < 6; i++) { run(200); desktop_advance(1000); } run(300); check(card == 1, "a car or headphones on the station: the card shows");
    heard = false; for (int i = 0; i < 6; i++) { run(200); desktop_advance(1000); } run(300); check(card == 0, "out of the car: it goes");
    desktop_phone(1, 1, 1); run(300); check(card == 1, "the app opened by hand: the card shows");
}
int main(void) {
    desktop_caps(PH_CAP_EXT | PH_CAP_SHOWN); desktop_start(); desktop_phone(1, 1, 1); run(1500);
    desktop_event(PHONE_EV_PAGE(1)); run(1500);
    check(desktop_screen()->row_count == 9, "the queue shows its songs");
    desktop_event(PHONE_EV_ROW_FOCUS(3)); desktop_event(PHONE_EV_ROW(3)); desktop_event(PHONE_EV_PAGE(2));   // a song picked, Explore opened at once
    run(2500);
    check(loads == 1 && shows("K0"), "Explore loads when opened while the song changes");
    desktop_event(EV_PLAYLISTS); desktop_event(EV_HISTORY); run(1500);
    check(!strncmp(desktop_screen()->rows[0].title, "K4", 2), "two buttons in a row: the last one's list");
    desktop_event(EV_HOME); run(800);
    line(0, 1); right();
    check(ring() == 1, "the ring is on the tile with the selector");
    desktop_event(EV_OFF_ROWS); run(100);
    check(ring() == -1, "no ring once the selector is on a button");
    opened = 0; press(0); press(1); run(300);
    check(desktop_screen()->page != 4 && !opened, "Cross on a button: the lines left half focused do nothing");
    line(0, 1); down(1); int at = ring(); press(0); press(2); press(at_line); run(200);        // one Cross, as the PS5 sends it
    check(desktop_screen()->page == 4, "Cross on a line opens the playlist's page");
    run(600);
    char want[16]; snprintf(want, sizeof want, "id%d", at);
    check(!strcmp(asked, want), "the playlist opened is the one selected");
    check(!strncmp(desktop_screen()->rows[0].title, "K9", 2) && desktop_screen()->row_count == 7, "its songs are listed");
    played = 0; press(1); run(300); check(!played, "Cross on Play: no song of the list is picked by a leftover tile");
    desktop_event(PHONE_EV_ROW_FOCUS(2)); press(7); press(2); press(1); run(400);
    check(played == 1 && !strcmp(track, "id2"), "Cross on a song plays that song, once");
    desktop_event(EV_BACK); run(100); check(desktop_screen()->page == 2, "the back button goes to Explore");
    run(400);
    check(shows("K0") && ring() == -1, "back in Explore: the covers, no ring left behind");
    slow_songs = 3000; line(0, 1); opened = 0; press(0); run(300);            // a playlist of 1000 songs: half a minute
    int before = polls, acted = actions;
    run(1000); desktop_event(EV_NEXT); run(1000);
    check(polls > before, "what plays goes on being asked while a long playlist comes");
    check(actions == acted + 1, "and the buttons work");
    desktop_event(EV_BACK); run(200); line(0, 1); press(0); run(2200);          // the same one again, still on its way
    check(opened == 1 && desktop_screen()->row_count == 7, "opened again meanwhile: not asked for twice");
    slow_songs = 0; desktop_event(EV_BACK); run(400);
    moves(); card_checks();
    printf("phone explore: %s\n", bad ? "FAILED" : "all passed"); fflush(stdout); _exit(bad != 0);
}
