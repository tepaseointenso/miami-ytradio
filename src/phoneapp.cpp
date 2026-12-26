// The optional iFruit phone app (phone/, a FruitBasket app: github.com/hadobedo/FruitBasket), carried inside the radio.
// The radio installs the same way as before; when FruitBasket is on the console (/data/fruitbasket), it also puts the
// phone app in /data/fruitbasket/apps/miami_ytradio, the way FruitBasket's own installers do. Without FruitBasket it does
// nothing. FruitBasket starts installed apps when it starts; when the app changed it is also started now through the
// ELF loader (a copy already running gives way to it). Turned off in FruitBasket: left off.
// Uninstalled in FruitBasket: not put back (/data/vi-ytm/phone-app.txt remembers it was installed once).
#include "phoneapp.h"
#include "yt/log.hpp"
#include <arpa/inet.h>
#include <cstdio>
#include <cstring>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#if __has_include("phone_app_gen.h")
#include "phone_app_gen.h"   // PHONE_APP_ELF / PHONE_APP_JSON (+ sizes), tools/embed_phone_app.py
#endif

#ifdef PHONE_APP_ELF_SIZE
static const char *FB = "/data/fruitbasket", *DIR = "/data/fruitbasket/apps/miami_ytradio", *MARK = "/data/vi-ytm/phone-app.txt";

static bool exists(const std::string &p) { struct stat st; return !stat(p.c_str(), &st); }
static bool same_file(const std::string &path, const unsigned char *data, size_t n) {
    FILE *f = fopen(path.c_str(), "rb"); if (!f) return false;
    std::string cur(n + 1, '\0');   // on the heap: a payload thread's stack is small
    size_t r = fread(&cur[0], 1, n + 1, f);
    fclose(f);
    return r == n && !memcmp(cur.data(), data, n);
}
// a temporary file renamed over the old one: an interrupted write leaves the old version whole
static bool put(const std::string &name, const unsigned char *data, size_t n) {
    std::string dst = std::string(DIR) + "/" + name, tmp = std::string(DIR) + "/." + name + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb"); if (!f) return false;
    bool ok = fwrite(data, 1, n, f) == n; ok &= fflush(f) == 0; fsync(fileno(f)); ok &= fclose(f) == 0;
    if (!ok || rename(tmp.c_str(), dst.c_str())) { unlink(tmp.c_str()); return false; }
    return true;
}
static bool start_now() {   // the ELF loader: the app's newest run wins
    int s = socket(AF_INET, SOCK_STREAM, 0); if (s < 0) return false;
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(9021); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bool ok = !connect(s, (sockaddr *)&a, sizeof a);
    for (size_t o = 0; ok && o < PHONE_APP_ELF_SIZE; ) { ssize_t w = write(s, PHONE_APP_ELF + o, PHONE_APP_ELF_SIZE - o); if (w <= 0) ok = false; else o += (size_t)w; }
    close(s); return ok;
}
void phone_app_install() {
    if (!exists(FB)) { yt::log::line("phone app: no FruitBasket on this console, skipped"); return; }
    if (!exists(DIR) && exists(MARK)) { yt::log::line("phone app: uninstalled in FruitBasket, left out"); return; }
    mkdir("/data/fruitbasket/apps", 0777); mkdir(DIR, 0777);
    bool changed = !same_file(std::string(DIR) + "/app.elf", PHONE_APP_ELF, PHONE_APP_ELF_SIZE) ||
                   !same_file(std::string(DIR) + "/app.json", PHONE_APP_JSON, PHONE_APP_JSON_SIZE);
    if (changed && (!put("app.elf", PHONE_APP_ELF, PHONE_APP_ELF_SIZE) || !put("app.json", PHONE_APP_JSON, PHONE_APP_JSON_SIZE))) {
        yt::log::line("phone app: could not write %s", DIR); return;
    }
    if (FILE *m = fopen(MARK, "w")) { fputs("The iFruit app was installed in FruitBasket\n", m); fclose(m); }
    if (!changed) { yt::log::line("phone app: up to date in FruitBasket"); return; }
    if (exists(std::string(DIR) + "/disabled")) { yt::log::line("phone app: updated, turned off in FruitBasket"); return; }
    // started now; with FruitBasket not running yet it waits for it, and FruitBasket's own start of it takes over
    yt::log::line(start_now() ? "phone app: installed and started" : "phone app: installed, starts with FruitBasket next time");
}
#else
void phone_app_install() { yt::log::line("phone app: not in this build"); }
#endif
