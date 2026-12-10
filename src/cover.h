#pragma once
#include <string>
#include <vector>
// vi-ytm 1.0.6: a picture for the wheel icon: a JPEG (a YouTube cover, a station logo) cut to its centre square and
// scaled to 128x128 RGBA (65536 bytes). false = not a JPEG / not downloaded.
bool cover_from_jpeg(const unsigned char *jpeg,size_t n,std::vector<unsigned char> &rgba);
bool cover_from_url(const std::string &url,std::vector<unsigned char> &rgba);
