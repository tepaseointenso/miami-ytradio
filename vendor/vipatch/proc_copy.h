/* vi-ytm 2.1: the SDK's kernel_proc_copyin / kernel_proc_copyout, one page at a time.
   When the direct way (mdbg) is refused, they go page by page, but every step takes min(rest of the page, the WHOLE
   length) instead of what is left. A copy that crosses a 4 KB page then goes on past its end by as many bytes as it had
   done before the page: up to 496 bytes after a wheel picture's last row, over the header of the game's next heap block
   (int 0x41 at RVA 0xF2297 on 2026-12-16 and 2026-12-26). A copy that stays inside one page is exact.
   The game's GPU memory (0x80000000000..0xF0000000000: some of its texts live there) is refused: the direct way stops the
   whole console on a block the game has reserved but not filled yet, as while it loads (found by FruitBasket 0.3.8).
   There only the page tables are used (phys_rw; rc_rd and game_wr in vipatch.c). */
#ifndef PROC_COPY_H
#define PROC_COPY_H
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
static int gpu_range(uint64_t va, size_t n) { return n && va < 0xF0000000000ull && (va >= 0x80000000000ull || n > 0x80000000000ull - va); }
static size_t proc_step(uint64_t va, size_t n) { size_t c = 0x1000 - (size_t)(va & 0xfff); return c < n ? c : n; }
static int proc_in(pid_t pid, const void *src, intptr_t va, size_t n) {
    const uint8_t *p = (const uint8_t *)src;
    if (gpu_range((uint64_t)va, n)) return -1;
    while (n) {
        size_t c = proc_step((uint64_t)va, n);
        if (kernel_proc_copyin(pid, (void *)p, va, c)) return -1;
        p += c; va += (intptr_t)c; n -= c;
    }
    return 0;
}
static int proc_out(pid_t pid, intptr_t va, void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    if (gpu_range((uint64_t)va, n)) return -1;
    while (n) {
        size_t c = proc_step((uint64_t)va, n);
        if (kernel_proc_copyout(pid, va, p, c)) return -1;
        p += c; va += (intptr_t)c; n -= c;
    }
    return 0;
}
#define kernel_proc_copyin(pid, src, va, n) proc_in(pid, src, va, n)
#define kernel_proc_copyout(pid, va, dst, n) proc_out(pid, va, dst, n)
#endif
