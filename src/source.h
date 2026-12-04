#pragma once
#include <string>
#include <vector>
#include <atomic>
#include <functional>
struct Track{std::string id,title,artist;};
struct Song{Track track;std::vector<unsigned char> bytes;std::string error;int itag=0,kbps=0;};
std::string source_id(const std::string &value,const std::string &key);
// Reads a playlist page by page: page() gets all songs so far after each page (false = stop). Signed in, through the
// account (private playlists too); otherwise anonymously. name = the playlist's title (empty for a single song).
bool source_playlist(const std::string &value,std::string &name,std::string &error,const std::function<bool(const std::vector<Track>&)> &page);
// Songs YouTube answers a search with (at most 20; no live streams or very long videos). Signed in, through the account
// token; anonymously when that fails.
struct Found{std::string id,title,artist,thumb;};
std::vector<Found> source_search(const std::string &query,std::string &error);
Song source_song(const Track &track,const std::atomic<unsigned> &generation,unsigned expected);
// Audio quality: which of the formats YouTube offers is downloaded first (the others stay as fallbacks, in order).
// Only auto is used for now (no setting on the page); the fixed levels stay for a later Premium option.
//  auto   = high while downloads are fast, normal or low when the last song came in slowly
//  high   = the highest bitrate (Opus ~130-160 kbps, itag 251)
//  normal = the best at or under ~100 kbps (Opus ~70 kbps, itag 250)
//  low    = the best at or under ~64 kbps (Opus ~50 kbps, itag 249)
enum Quality{QUALITY_AUTO=0,QUALITY_HIGH=1,QUALITY_NORMAL=2,QUALITY_LOW=3};
void source_set_quality(int q);
int source_quality();
const char *quality_name(int q);
int quality_from_name(const std::string &name); /* -1 when not one of the names above */
