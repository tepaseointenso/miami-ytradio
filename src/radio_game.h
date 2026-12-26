#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void *radio_game_run(void *unused);
int radio_pcm_push(const int16_t *pcm,size_t frames);
void radio_pcm_flush(void);
void radio_track_title(const char *title,const char *artist);
void radio_track_preview(const char *title,const char *artist);
/* the wheel name of the station (the playlist's title); empty = "YT Music" */
void radio_station_name(const char *name);
int radio_game_status(uint32_t values[8]);
/* vi-ytm 2.1: 1 while a car or headphones in the game are tuned to our station */
int radio_heard(void);
void radio_volume(int volume);
int radio_game_diag(char *out,size_t cap);
void radio_game_quiesce(void);
void radio_shuffle_shown(int on);
void radio_volume_shown(int v);
/* a PS5 system notification with this text as it is (no prefix) */
void radio_notify(const char *text);
/* vi-ytm 1.0.6: the wheel icon of our station: a 128x128 RGBA picture under a key (made once per key and game), NULL =
   the default Miami YT icon */
void radio_icon_set(const char *key,const unsigned char *rgba);
/* vi-ytm 2.1: 1 = a texture for this key was made in this game already; how many more pictures can be made in this game */
int radio_icon_known(const char *key);
int radio_icon_room(void);
#ifdef __cplusplus
}
#endif
