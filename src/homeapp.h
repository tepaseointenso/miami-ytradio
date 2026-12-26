#pragma once
#include <string>
// puts the "Miami YTRadio" tile on the home screen (once; again when its files changed or were removed)
void home_app_install(int port);
// the QR code of text as an SVG document; empty when it does not fit
std::string qr_svg(const std::string &text);
#include <vector>
// vi-ytm 2.1: the same code as 128 x 128 RGBA (black on white, a quiet zone of 4): the phone app's settings show it
std::vector<unsigned char> qr_rgba128(const std::string &text);
// the page the tile opens in the console's browser: QR code and address of the settings page
std::string app_page(const std::string &ip, int port);
// the logo (the tile icon, 512x512 PNG), served as /logo.png
std::string app_icon_png();
