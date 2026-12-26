/* VI-Patch radio inject (RADIO-INJECT.md): our songs played by the game's own wave player.
 * v2 (stations per folder + live label): besides RS.target, every sound id set in the bitmap RIBM gets the ring.
 * Installed as slot 0 of the game's wave player vtable (RVA 0xA395598, original GenerateFrame 0x6049F0).
 *   1. run the game's GenerateFrame (it decodes 256 samples per channel into the mixer buffers)
 *   2. if this wave player belongs to the target station (word +0x34 == RS.target), overwrite its channel buffers
 *      with 256 frames of our music from the ring (filled by vi-radio.elf through game memory writes)
 * One 256-frame block per mixer tick (game clock [[0xE7BB860] + 0x1548]): every source of the station in the same tick
 * (car, portable radio, both channels) gets the same block.
 * Code pages are execute-only: no constants in memory (K() = immediates), the link fails if anything lands in .rodata.
 */
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
typedef short s16;

#define NFR  65536u                 /* ring frames (stereo int16), 1.36 s */
#define BLK  0xC00u               /* block: 256 float L, 256 float R, 256 float mono */
#define RING_BYTES (BLK + NFR * 4u)
#define MAGIC 0x44415249u           /* "IRAD": the payload wrote the state */
#define REBUF 4096u                 /* vi-ytm 2.1: frames queued before the music (re)starts, 85 ms */

struct RS {                         /* own block 0xE804E00 (RVA; vi-ytm, was bss 0xE7C6E00), 0x50 bytes */
    u64 mallocfn;                   /* +0x00 payload: game's malloc */
    u64 ring;                       /* +0x08 cave: block (BLK) + NFR frames (int16 stereo) */
    u32 wpos;                       /* +0x10 player: frames written */
    u32 rpos;                       /* +0x14 cave: frames played */
    u32 target;                     /* +0x18 payload: station sound id (station +0x8), 0xFFFF = none */
    u32 clock;                      /* +0x1C cave: last mixer tick */
    float gain;                     /* +0x20 player: volume / 32768 */
    u32 have;                       /* +0x24 cave: 1 = playing, 0 = silent until REBUF frames are queued (vi-ytm 2.1) */
    u32 lock;                       /* +0x28 cave: malloc done once */
    u32 ver;                        /* +0x2C payload: MAGIC */
    u32 calls, hits, under, allocs; /* +0x30 counters */
    u32 flushreq;                   /* +0x40 player: ++ = drop what is queued (next / previous track) */
    u32 flushseen;                  /* +0x44 cave */
    u32 frames;                     /* +0x48 cave: blocks taken from the ring */
    u32 lastch;                     /* +0x4C cave: channels of the last hit */
};

extern struct RS RIST __attribute__((visibility("hidden")));
extern u64 AUDG __attribute__((visibility("hidden")));     /* [0xE7BB860] audio globals, +0x1548 = mixer tick */
extern u64 OUTG __attribute__((visibility("hidden")));     /* [0xDD42B98] +0x28 = mixer channel buffers */
extern u8 GENF(void *wp) __attribute__((visibility("hidden")));
extern const volatile u8 RIBM[] __attribute__((visibility("hidden")));   /* own 0xE802C00: 1024-bit map of extra station sound ids (payload) */
/* own 0xE802C80 (vi-ytm 1.0.5): {u32 calls this tick, u32 calls last tick, u32 ticks with more than one, u32 max}. The game
   sometimes runs a second wave player of the station for a moment (song change, wheel): both got the full block and the
   music played twice as loud, saturated (users' reports; console 2026-12-06: 207 doubled ticks while skipping). Now the
   block is divided by last tick's call count, so the sum stays at the chosen volume and no source is muted.
   vi-ytm 2.1: divided for any count (it was left whole from 9 up: saturated), and a source beyond last tick's count
   stays silent for that one tick, so the sum is never above the chosen volume when sources appear. */
extern volatile u32 RIX[] __attribute__((visibility("hidden")));

static inline float K(u32 bits) { float f; __asm__("movd %1, %0" : "=x"(f) : "r"(bits)); return f; }

u8 ri_gen(u8 *wp) {
    u8 r = GENF(wp);
    volatile struct RS *s = &RIST;
    if (s->ver != MAGIC) return r;
    s->calls++;
    u8 *ring = (u8 *)s->ring;
    if (!ring) {                                            /* first call: the game's malloc gives us the ring, once */
        if (s->mallocfn && !__atomic_exchange_n(&s->lock, 1u, __ATOMIC_ACQ_REL)) {
            /* vi-ytm 1.0.4: + 4 KB guard after the ring, filled and checked by the payload (ring_guard, radio_game.c;
               console 2026-12-04: the game aborted twice in its malloc on the heap chunk right after the ring). 1.0.4
               patched this size into the binary only; 1.0.5 rebuilt from here without it and the guard fill broke the
               game's next heap chunk (crash at load, console 2026-12-06). */
            void *p = ((void *(*)(u64))s->mallocfn)(RING_BYTES + 0x1000u);
            s->allocs++;
            if (p) s->ring = (u64)p;
        }
        return r;
    }
    if (!r) return r;
    u32 id = *(const u16 *)(wp + 0x34);                     /* target, or any station the payload marked: folder stations, */
    /* vi-ytm 2.1: 0xFFFF = no station: the target before ours is found, and the id of every sound that is not of a station
       (console 2026-12-26: 84 of them got the station's block in one tick) */
    if (id == 0xFFFFu) return r;
    if (id != (u16)s->target && !(id < 1024 && (RIBM[id >> 3] >> (id & 7) & 1))) return r;   /* the live label hop */
    u64 g = AUDG, o = OUTG;
    if (!g || !o) return r;
    u64 ob = *(const u64 *)(o + 0x28);
    if (!ob) return r;
    u32 clk = *(const volatile u32 *)(g + 0x1548);
    u32 old = s->clock;
    float *blk = (float *)ring;
    if (clk != old && __atomic_compare_exchange_n(&s->clock, &old, clk, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) {
        u32 w = s->wpos, rp = s->rpos;
        if (s->flushreq != s->flushseen) { s->flushseen = s->flushreq; rp = w; }
        u32 avail = w - rp;
        if (avail > NFR) { rp = w; avail = 0; }             /* player restarted / far behind: start fresh */
        u32 n = __atomic_exchange_n(&RIX[0], 0u, __ATOMIC_ACQ_REL);
        RIX[1] = n;
        if (n > 1) { RIX[2]++; if (n > RIX[3]) RIX[3] = n; }
        float gn = s->gain, half = K(0x3f000000u);
        if (n > 1) gn = gn / (float)(int)n;
        /* vi-ytm 2.1: when the queue runs dry the music fades out over its last block and comes back, faded in, once REBUF
           frames are queued. Before, every 256 frames that trickled in were played at once between silent blocks: 5 ms
           of music, 5 ms of nothing, heard as a loud buzz / whistle (issues #13, #16). */
        int ok = s->have ? avail >= 256 : avail >= REBUF;
        float g = K(0), step = K(0);                        /* nothing queued: silence, never the game's song */
        if (ok) {
            int last = avail < 512;
            if (s->have) g = gn;
            step = ((last ? K(0) : gn) - g) * K(0x3b800000u);   /* 1 / 256 */
            s->have = !last;
        } else s->have = 0;
        const s16 *src = (const s16 *)(ring + BLK);
        for (u32 k = 0; k < 256; k++) {
            u32 j = ((rp + k) & (NFR - 1)) * 2;
            float l = (float)src[j] * g, rr = (float)src[j + 1] * g;
            g += step;
            blk[k] = l; blk[256 + k] = rr; blk[512 + k] = (l + rr) * half;
        }
        if (ok) { rp += 256; s->frames++; } else s->under++;
        s->rpos = rp;
    }
    u32 lim = RIX[1];
    int mute = __atomic_fetch_add(&RIX[0], 1u, __ATOMIC_ACQ_REL) >= (lim ? lim : 1u);
    u32 ch = *(const u16 *)(wp + 0x78);
    if (ch > 8) ch = 8;
    for (u32 i = 0; i < ch; i++) {
        u32 slot = *(const u16 *)(wp + 8 + 2 * i);
        if (slot == 0xFFFF) continue;
        const float *c = blk + (ch == 1 ? 512 : (i & 1) * 256);
        void *out = (void *)(ob + (u64)slot * 0x400);
        u64 n = 256;
        if (mute) __asm__ volatile("rep stosl" : "+D"(out), "+c"(n) : "a"(0) : "memory");
        else __asm__ volatile("rep movsl" : "+D"(out), "+S"(c), "+c"(n) : : "memory");
    }
    s->lastch = ch;
    s->hits++;
    return r;
}
