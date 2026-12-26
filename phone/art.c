// BC7 encoder adapted from FruityMusic, Copyright (C) 2026 hadobedo.
// GPL-3.0-or-later. https://github.com/hadobedo/FruityMusic
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdio.h>
#include "radio.h"
// ---- BC7 mode 6 (one subset, RGBA 7+7 bit endpoints with a p-bit each, 4-bit indices) ----
static const int W4[16] = { 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 };

static void put(uint8_t *o, int *bit, uint32_t v, int n) {
    for (int i = 0; i < n; i++, (*bit)++) if ((v >> i) & 1) o[*bit >> 3] |= (uint8_t)(1 << (*bit & 7));
}
// endpoint v[4] (0..255) -> 7-bit c[4] + p, chosen for the smallest error; e = the decoded endpoint
static void quant(const float v[4], int c[4], int *p, int e[4]) {
    int best = 1 << 30;
    for (int pp = 0; pp < 2; pp++) {
        int cc[4], ee[4], err = 0;
        for (int k = 0; k < 4; k++) {
            int q = (int)((v[k] - pp) / 2.0f + 0.5f);
            if (q < 0) q = 0; if (q > 127) q = 127;
            cc[k] = q; ee[k] = (q << 1) | pp;
            int d = ee[k] - (int)(v[k] + 0.5f); err += d * d;
        }
        if (err < best) { best = err; *p = pp; memcpy(c, cc, sizeof cc); memcpy(e, ee, sizeof ee); }
    }
}
static void bc7_block(const uint8_t px[16][4], uint8_t out[16]) {
    float mean[4] = {0}, cov[4][4] = {{0}};
    for (int i = 0; i < 16; i++) for (int k = 0; k < 4; k++) mean[k] += px[i][k] / 16.0f;
    for (int i = 0; i < 16; i++) for (int a = 0; a < 4; a++) for (int b = 0; b < 4; b++)
        cov[a][b] += (px[i][a] - mean[a]) * (px[i][b] - mean[b]);
    float ax[4] = { 1, 1, 1, 0.25f };                       // principal axis by power iteration
    for (int it = 0; it < 8; it++) {
        float nx[4] = {0}, m = 0;
        for (int a = 0; a < 4; a++) for (int b = 0; b < 4; b++) nx[a] += cov[a][b] * ax[b];
        for (int a = 0; a < 4; a++) if (nx[a] * nx[a] > m) m = nx[a] * nx[a];
        if (m < 1e-6f) break;
        float s = 1.0f / __builtin_sqrtf(m);
        for (int a = 0; a < 4; a++) ax[a] = nx[a] * s;
    }
    float tmin = 1e9f, tmax = -1e9f, l2 = 0;
    for (int a = 0; a < 4; a++) l2 += ax[a] * ax[a];
    for (int i = 0; i < 16; i++) {
        float t = 0;
        for (int a = 0; a < 4; a++) t += (px[i][a] - mean[a]) * ax[a];
        t /= l2 > 1e-6f ? l2 : 1;
        if (t < tmin) tmin = t; if (t > tmax) tmax = t;
    }
    if (l2 <= 1e-6f) tmin = tmax = 0;
    float v0[4], v1[4];
    for (int a = 0; a < 4; a++) {
        v0[a] = mean[a] + tmin * ax[a]; v1[a] = mean[a] + tmax * ax[a];
        if (v0[a] < 0) v0[a] = 0; if (v0[a] > 255) v0[a] = 255;
        if (v1[a] < 0) v1[a] = 0; if (v1[a] > 255) v1[a] = 255;
    }
    int c0[4], c1[4], p0, p1, e0[4], e1[4];
    quant(v0, c0, &p0, e0); quant(v1, c1, &p1, e1);
    int pal[16][4], idx[16];
    for (int j = 0; j < 16; j++) for (int a = 0; a < 4; a++) pal[j][a] = ((64 - W4[j]) * e0[a] + W4[j] * e1[a] + 32) >> 6;
    for (int i = 0; i < 16; i++) {
        int best = 1 << 30, bj = 0;
        for (int j = 0; j < 16; j++) {
            int d = 0;
            for (int a = 0; a < 4; a++) { int x = pal[j][a] - px[i][a]; d += x * x; }
            if (d < best) { best = d; bj = j; }
        }
        idx[i] = bj;
    }
    if (idx[0] & 8) {                                       // anchor index has 3 bits: its top bit must be 0
        int t[4]; memcpy(t, c0, sizeof t); memcpy(c0, c1, sizeof t); memcpy(c1, t, sizeof t);
        int tp = p0; p0 = p1; p1 = tp;
        for (int i = 0; i < 16; i++) idx[i] = 15 - idx[i];
    }
    memset(out, 0, 16);
    int bit = 0;
    put(out, &bit, 1u << 6, 7);
    for (int a = 0; a < 4; a++) { put(out, &bit, (uint32_t)c0[a], 7); put(out, &bit, (uint32_t)c1[a], 7); }
    put(out, &bit, (uint32_t)p0, 1); put(out, &bit, (uint32_t)p1, 1);
    put(out, &bit, (uint32_t)idx[0], 3);
    for (int i = 1; i < 16; i++) put(out, &bit, (uint32_t)idx[i], 4);
}
// The Vault's icon texture is GPU-swizzled: block (x, y) of the 64x64 blocks sits at block address bits
// y0 y1 x0 x1 y2 x2 y3 x3 x4 x5 y4 y5 (bit 0 first). Found from the game's own icon (decodes cleanly only this way).
static uint32_t swz(uint32_t x, uint32_t y) {
    return ((y & 1) << 0) | ((y >> 1 & 1) << 1) | ((x & 1) << 2) | ((x >> 1 & 1) << 3) | ((y >> 2 & 1) << 4) |
           ((x >> 2 & 1) << 5) | ((y >> 3 & 1) << 6) | ((x >> 3 & 1) << 7) | ((x >> 4 & 1) << 8) | ((x >> 5 & 1) << 9) |
           ((y >> 4 & 1) << 10) | ((y >> 5 & 1) << 11);
}
// n x n RGBA -> (n/4)^2 blocks in the texture's order: 16 x 16-block tiles, row by row, each tiled as swz() says
static void bc7_encode(const uint8_t *rgba, uint8_t *out, int n) {
    uint8_t px[16][4];
    uint32_t tiles = (uint32_t)n / 64;
    for (int by = 0; by < n / 4; by++)
        for (int bx = 0; bx < n / 4; bx++) {
            for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++)
                memcpy(px[y * 4 + x], rgba + ((by * 4 + y) * n + bx * 4 + x) * 4, 4);
            uint32_t tile = ((uint32_t)by >> 4) * tiles + ((uint32_t)bx >> 4);
            bc7_block(px, out + ((tile << 8) | (swz((uint32_t)bx & 15, (uint32_t)by & 15) & 0xff)) * 16);
        }
}


// The radio's wheel picture (128 x 128 RGBA, from GET /api/phone/cover) -> the phone's 256 x 256 cover: scaled up
// 2x (bilinear), then BC7. The radio downloads and cuts the cover; the phone app opens no Internet connection.
#define N 256
void radio_art_encode(const unsigned char *src, unsigned char out[65536]) {
    static uint8_t rgba[N * N * 4];
    const int S = 128;
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            float fx = (x + 0.5f) / 2 - 0.5f, fy = (y + 0.5f) / 2 - 0.5f;
            int x0 = fx < 0 ? 0 : (int)fx, y0 = fy < 0 ? 0 : (int)fy;
            int x1 = x0 + 1 < S ? x0 + 1 : S - 1, y1 = y0 + 1 < S ? y0 + 1 : S - 1;
            float ax = fx - x0, ay = fy - y0;
            if (ax < 0) ax = 0;
            if (ay < 0) ay = 0;
            for (int k = 0; k < 4; k++) {
                float a = src[(y0 * S + x0) * 4 + k] * (1 - ax) + src[(y0 * S + x1) * 4 + k] * ax;
                float b = src[(y1 * S + x0) * 4 + k] * (1 - ax) + src[(y1 * S + x1) * 4 + k] * ax;
                rgba[(y * N + x) * 4 + k] = (uint8_t)(a * (1 - ay) + b * ay + 0.5f);
            }
        }
    memset(out, 0, 65536);
    bc7_encode(rgba, out, N);
}
// a list row's picture: the radio's 128 x 128 RGBA as it is
void radio_thumb_encode(const unsigned char *rgba, unsigned char out[16384]) {
    memset(out, 0, 16384);
    bc7_encode(rgba, out, 128);
}
