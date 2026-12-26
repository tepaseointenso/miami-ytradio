/* The page-safe copies of vendor/vipatch/proc_copy.h against a stand-in with the SDK's own fault (see there).
   cc -o t tests/test_proc_copy.c && ./t */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>
static uint8_t game[0x40000];
static int gpu_calls;   /* copies that reached the SDK in the game's GPU memory: must stay 0 */
static int gpu(intptr_t va) { return (uint64_t)va >= 0x80000000000ull && (uint64_t)va < 0xF0000000000ull; }
static int kernel_proc_copyin(pid_t p, void *s, intptr_t va, size_t n) {
    (void)p; size_t o = 0; if (gpu(va)) { gpu_calls++; return 0; }
    do { size_t c = 0x1000 - ((va + o) & 0xfff); if (c > n) c = n; memcpy(game + va + o, (uint8_t *)s + o, c); o += c; } while (o < n);
    return 0;
}
static int kernel_proc_copyout(pid_t p, intptr_t va, void *d, size_t n) {
    (void)p; size_t o = 0; if (gpu(va)) { gpu_calls++; return 0; }
    do { size_t c = 0x1000 - ((va + o) & 0xfff); if (c > n) c = n; memcpy((uint8_t *)d + o, game + va + o, c); o += c; } while (o < n);
    return 0;
}
static int (*sdk_in)(pid_t, void *, intptr_t, size_t) = kernel_proc_copyin;
#include "../vendor/vipatch/proc_copy.h"
static size_t past(size_t end) { size_t k = 0; for (size_t i = end; i < sizeof game; i++) if (game[i] != 0xEE) k++; return k; }
int main(void) {
    static uint8_t src[0x10000 + 0x2000], back[0x10000 + 0x2000]; int bad = 0, sdk_bad = 0;
    for (size_t i = 0; i < sizeof src; i++) src[i] = (uint8_t)(i * 7 % 0xE0);
    for (size_t a = 0; a < 0x1000; a += 16) {                    /* a picture at every place in a page, row by row */
        memset(game, 0xEE, sizeof game);
        for (int r = 0; r < 128; r++) sdk_in(1, src + r * 512, (intptr_t)(0x4000 + a + r * 512), 512);
        sdk_bad += past(0x4000 + a + 0x10000) != 0;
        memset(game, 0xEE, sizeof game);
        for (int r = 0; r < 128; r++) kernel_proc_copyin(1, src + r * 512, (intptr_t)(0x4000 + a + r * 512), 512);
        bad += past(0x4000 + a + 0x10000) != 0 || memcmp(game + 0x4000 + a, src, 0x10000) != 0;
        memset(back, 0xAA, sizeof back);
        kernel_proc_copyout(1, (intptr_t)(0x4000 + a), back, 0x10000);
        bad += memcmp(back, src, 0x10000) != 0 || back[0x10000] != 0xAA;
    }
    static const uint64_t in[] = {0x80000000000ull, 0x80461f2ab20ull, 0xEFFFFFFFFFFull}, out[] = {0x7FFFFFFFFF0ull, 0xF0000000000ull, 0x1117e6c000ull};
    uint8_t b[32];
    for (int i = 0; i < 3; i++) {
        bad += !kernel_proc_copyin(1, b, (intptr_t)in[i], 8) || !kernel_proc_copyout(1, (intptr_t)in[i], b, 8);
        bad += gpu_range(out[i], 16) != 0;
    }
    bad += !gpu_range(0x7FFFFFFFFF0ull, 17) || gpu_calls;
    printf("SDK alone: %d of 256 places write past the picture; page-safe: %d wrong\n", sdk_bad, bad);
    printf(bad || !sdk_bad ? "proc copy: FAILED\n" : "proc copy: all passed\n");
    return bad || !sdk_bad;
}
