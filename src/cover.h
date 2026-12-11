#pragma once
#include <string>
#include <vector>
// vi-ytm 1.0.6: a picture for the wheel icon: a JPEG (a YouTube cover, a station logo) cut to its centre square and
// scaled to 128x128 RGBA (65536 bytes). false = not a JPEG / not downloaded.
bool cover_from_jpeg(const unsigned char *jpeg,size_t n,std::vector<unsigned char> &rgba);
bool cover_from_url(const std::string &url,std::vector<unsigned char> &rgba);
// vi-ytm 2.1: one key per picture, not per song: a cover that looks like one already seen (an album's cover on each of
// its songs, saved by YouTube as a different JPEG every time) gets that one's key, so the game makes one texture for it.
// Compared on a 16x16 colour average, the same when the mean difference is under 8 of 255 per channel (real YouTube
// covers: the same one re-saved or scaled 0.5-5.4, different ones 21.5 and more; tests/test_cover_key.cpp).
std::string cover_key(const std::vector<unsigned char> &rgba);
int cover_distance(const std::vector<unsigned char> &a,const std::vector<unsigned char> &b);   // for tests: mean difference x10
