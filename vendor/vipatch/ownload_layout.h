#ifndef OWNLOAD_LAYOUT_H
#define OWNLOAD_LAYOUT_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <limits.h>

#define OL_TEMPLATE_RVA 0x8F69380u
static const char OL_HEX[] = "5051b801000000b903000000f00fb10d5cc185055958755b50515256574150415141524153554889e54883e4f0488d3d4c6c8905be000004008b1535c18505b9125000004983c8ff4531c9ff1517c1850548890520c18505c7050ec18505020000004889ec5d415b415a415941585f5e5a595883bbb005000000e90a904aff";

/* Relocate the unmodified template first. Apply any Gyro tail afterwards. */
static inline int own_loader_relocate(uint8_t *code, size_t n, uint32_t destination) {
    static const unsigned offsets[] = {0x10,0x30,0x3b,0x4d,0x54,0x5a,0x7b};
    if(n!=127)return -1;
    int32_t relocated[sizeof offsets/sizeof offsets[0]];
    for(unsigned i=0;i<sizeof offsets/sizeof offsets[0];i++) {
        int32_t old;memcpy(&old,code+offsets[i],4);
        int64_t value=(int64_t)old+OL_TEMPLATE_RVA-destination;
        if(value<INT32_MIN||value>INT32_MAX)return -1;
        relocated[i]=(int32_t)value;
    }
    for(unsigned i=0;i<sizeof offsets/sizeof offsets[0];i++)memcpy(code+offsets[i],&relocated[i],4);
    return 0;
}
static inline int own_loader_chain(uint8_t *code,size_t n,uint32_t destination,uint32_t target) {
    if(n!=127)return -1;
    int64_t value=(int64_t)target-((int64_t)destination+n-12+5);
    if(value<INT32_MIN||value>INT32_MAX)return -1;
    uint8_t tail[12];memset(tail,0x90,sizeof tail);tail[0]=0xe9;
    int32_t rel=(int32_t)value;memcpy(tail+1,&rel,4);memcpy(code+n-12,tail,12);
    return 0;
}
static inline int own_loader_slot_ok(const uint8_t *current,const uint8_t *code,size_t n) {
    if(!memcmp(current,code,n))return 1;
    for(size_t i=0;i<n;i++)if(current[i])return 0;
    return 1;
}
#endif
