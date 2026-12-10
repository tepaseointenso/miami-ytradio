#include "lang.h"
volatile int ui_game_es = -1;
#ifdef VI_YTM_HOST
#include <stdlib.h>
#include <string.h>
int ui_es(void) { if (ui_game_es >= 0) return ui_game_es; const char *l = getenv("LANG"); return l && !strncmp(l, "es", 2); }
#else
int sceSystemServiceParamGetInt(int id, int *value);
/* SCE_SYSTEM_SERVICE_PARAM_ID_LANG = 1; language ids 3 = Spanish, 20 = Spanish (Latin America). Read once: the
   console's language does not change while a payload runs without a restart of the system software UI. */
int ui_es(void) {
    static int es = -1;
    if (ui_game_es >= 0) return ui_game_es;
    if (es < 0) { int id = 1; if (sceSystemServiceParamGetInt(1, &id)) id = 1; es = id == 3 || id == 20; }
    return es;
}
#endif
