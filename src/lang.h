#pragma once
/* The language for everything the user reads (web page, notifications, wheel hint, messages): Spanish when
   the game (or, until the game's is known, the console) is set to Spanish (Spain or Latin America), English for every
   other language. */
#ifdef __cplusplus
extern "C" {
#endif
int ui_es(void);
/* The game's own language once known (radio_game.c): -1 = not yet, then 0 English, 1 Spanish. It wins over the console's. */
extern volatile int ui_game_es;
static inline const char *L(const char *es, const char *en) { return ui_es() ? es : en; }
#ifdef __cplusplus
}
#endif
