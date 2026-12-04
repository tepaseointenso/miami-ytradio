#ifndef RADIO_LAYOUT_H
#define RADIO_LAYOUT_H
#include <stdint.h>
#include <stddef.h>

/* Conservative envelope of the two text blobs in the supplied LPZ v1.3.
   Exclude reserved space even before LPZ has filled it. End is exclusive. */
#define RADIO_LPZ_TEXT_START 0x8F6A600u
#define RADIO_LPZ_TEXT_END 0x8F6BD31u
#define RADIO_ICON_FALLBACK 0x8F69C00u
static inline int radio_spans_overlap(uint32_t a,size_t an,uint32_t b,size_t bn) {
    return (uint64_t)a<(uint64_t)b+bn && (uint64_t)b<(uint64_t)a+an;
}
static inline int radio_icon_slot_allowed(uint32_t at,size_t len,uint32_t loader,size_t loader_len) {
    return (uint64_t)at+len<=UINT32_MAX+1ull &&
        !radio_spans_overlap(at,len,RADIO_LPZ_TEXT_START,RADIO_LPZ_TEXT_END-RADIO_LPZ_TEXT_START) &&
        (!loader||!radio_spans_overlap(at,len,loader,loader_len));
}
#endif
