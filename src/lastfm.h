#pragma once
// vi-ytm 2.1: Last.fm scrobbling. The user connects their Last.fm account from the page (Last.fm's desktop flow: a link
// to last.fm where they press "Allow"; no password on the console). Then every song that plays long enough (half its
// length or 4 minutes, Last.fm's rule; songs under 30 s never) is scrobbled, and the song that starts is sent as
// "Now playing". Scrobbles wait in a queue saved on the console while the network or Last.fm is down.
// Songs: YouTube Music songs and the songs of GTA stations (from the station's song list). Not: podcasts, DJs, ads,
// talk stations, long videos.
// The API key and secret come from the build (LASTFM_API_KEY / LASTFM_API_SECRET, tools/build.sh); without them the
// page shows Last.fm as not available.
#include <string>

void lastfm_init(const std::string &path);   // the file with the session and the queue (/data/vi-ytm/lastfm.json)
// {"available":bool,"connected":bool,"user":"...","state":"...","url":"...","error":"...","sent":N,"pending":N}
std::string lastfm_json();
void lastfm_login();    // asks Last.fm for a token in the background; lastfm_json() then has the link to open
void lastfm_logout();   // forgets the session (and the queue) on the console
// a song starts: artist and title as shown, length in seconds (0 = unknown). Empty title = nothing to scrobble now
// (a DJ, a podcast...): the song that was playing is no longer counted.
void lastfm_track(const std::string &artist,const std::string &title,unsigned length_s);
void lastfm_played(unsigned frames);   // audio frames (48 kHz) of the current song played since the last call

// for tests
std::string lastfm_md5_hex(const std::string &data);
std::string lastfm_clean_title(const std::string &title);
std::string lastfm_clean_artist(const std::string &artist);
