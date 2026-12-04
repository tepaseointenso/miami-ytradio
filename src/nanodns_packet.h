#ifndef NANODNS_PACKET_H
#define NANODNS_PACKET_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Small IPv4 A-query codec. No network or console imports: host-testable. */
static inline unsigned nd_u16(const unsigned char *p) { return ((unsigned)p[0]<<8)|p[1]; }
static inline int nd_skip_name(const unsigned char *buf,size_t len,size_t *pos) {
    while(*pos<len) {
        unsigned n=buf[(*pos)++];
        if(!n)return 0;
        if((n&0xc0)==0xc0) {
            if(*pos>=len)return -1;
            unsigned target=((n&0x3f)<<8)|buf[(*pos)++];
            return target<len?0:-1;
        }
        if(n>63||n>len-*pos)return -1;
        *pos+=n;
    }
    return -1;
}
static inline int nanodns_query(const char *name,uint16_t id,unsigned char *out,size_t cap,size_t *length) {
    if(!name||!*name||cap<17)return -1;
    memset(out,0,12);out[0]=(unsigned char)(id>>8);out[1]=(unsigned char)id;out[2]=1;out[5]=1;
    size_t pos=12;const char *label=name;
    while(*label) {
        const char *dot=strchr(label,'.');size_t n=dot?(size_t)(dot-label):strlen(label);
        if(!n||n>63||n+6>cap-pos||pos-12+n+2>255)return -1;
        out[pos++]=(unsigned char)n;memcpy(out+pos,label,n);pos+=n;
        if(!dot)break;
        label=dot+1;
    }
    out[pos++]=0;out[pos++]=0;out[pos++]=1;out[pos++]=0;out[pos++]=1;
    *length=pos;return 0;
}
static inline int nanodns_answer(const unsigned char *query,size_t qlen,const unsigned char *reply,size_t len,unsigned char ipv4[4]) {
    if(qlen<17||len<qlen||reply[0]!=query[0]||reply[1]!=query[1]||
       !(reply[2]&0x80)||(reply[2]&0x7a)||(reply[3]&0x0f)||nd_u16(reply+4)!=1)return -1;
    /* NanoDNS echoes the uncompressed question. Permit DNS case folding. */
    for(size_t i=12;i<qlen;i++) {
        unsigned a=query[i],b=reply[i];
        if(a>='A'&&a<='Z')a+=32;
        if(b>='A'&&b<='Z')b+=32;
        if(a!=b)return -1;
    }
    size_t pos=qlen;unsigned answers=nd_u16(reply+6);
    for(unsigned i=0;i<answers;i++) {
        if(nd_skip_name(reply,len,&pos)||len-pos<10)return -1;
        unsigned type=nd_u16(reply+pos),cls=nd_u16(reply+pos+2),n=nd_u16(reply+pos+8);pos+=10;
        if(n>len-pos)return -1;
        if(type==1&&cls==1&&n==4&&(reply[pos]|reply[pos+1]|reply[pos+2]|reply[pos+3])) {
            memcpy(ipv4,reply+pos,4);return 0;
        }
        pos+=n;
    }
    return -1;
}
#endif
