#include "../src/nanodns_packet.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static size_t answer(unsigned char *p) {
    static const unsigned char rr[]={0xc0,0x0c,0,1,0,1,0,0,0,60,0,4,1,2,3,4};
    memcpy(p,rr,sizeof rr);return sizeof rr;
}
int main(void) {
    unsigned char q[512],r[512],ip[4];size_t n;
    assert(!nanodns_query("youtube.com",0x1234,q,sizeof q,&n));
    assert(n==29&&q[0]==0x12&&q[1]==0x34&&q[2]==1&&q[5]==1);
    memcpy(r,q,n);r[2]=0x81;r[3]=0x80;r[7]=1;size_t len=n+answer(r+n);
    assert(!nanodns_answer(q,n,r,len,ip));assert(!memcmp(ip,"\1\2\3\4",4));
    for(size_t i=0;i<len;i++)assert(nanodns_answer(q,n,r,i,ip)==-1);
    r[0]^=1;assert(nanodns_answer(q,n,r,len,ip)==-1);r[0]^=1;
    r[2]|=2;assert(nanodns_answer(q,n,r,len,ip)==-1);r[2]&=~2;
    r[3]|=3;assert(nanodns_answer(q,n,r,len,ip)==-1);r[3]&=~3;
    r[5]=2;assert(nanodns_answer(q,n,r,len,ip)==-1);r[5]=1;
    r[13]='Y';assert(!nanodns_answer(q,n,r,len,ip));r[13]='z';assert(nanodns_answer(q,n,r,len,ip)==-1);r[13]='y';
    r[n]=0xff;r[n+1]=0xff;assert(nanodns_answer(q,n,r,len,ip)==-1);answer(r+n);
    memset(r+n+12,0,4);assert(nanodns_answer(q,n,r,len,ip)==-1);answer(r+n);
    /* A CNAME followed by an A record is accepted without chasing pointers. */
    r[7]=2;static const unsigned char cname[]={0xc0,0x0c,0,5,0,1,0,0,0,1,0,2,0xc0,0x0c};
    memcpy(r+n,cname,sizeof cname);len=n+sizeof cname+answer(r+n+sizeof cname);
    assert(!nanodns_answer(q,n,r,len,ip));
    assert(!nanodns_query("youtube.com.",1,q,sizeof q,&n));
    assert(nanodns_query("",1,q,sizeof q,&n)==-1);
    assert(nanodns_query("a..com",1,q,sizeof q,&n)==-1);
    char name[320];memset(name,'a',64);name[64]=0;assert(nanodns_query(name,1,q,sizeof q,&n)==-1);
    for(unsigned i=0;i<sizeof name-1;i++)name[i]=(i%64==63)?'.':'a';
    name[sizeof name-1]=0;
    assert(nanodns_query(name,1,q,sizeof q,&n)==-1);
    assert(nanodns_query("youtube.com",1,q,16,&n)==-1);
    assert(!nanodns_query("youtube.com",1,q,sizeof q,&n));
    for(unsigned i=0;i<10000;i++){size_t z=(unsigned)rand()%sizeof r;for(size_t j=0;j<z;j++)r[j]=(unsigned char)rand();(void)nanodns_answer(q,n,r,z,ip);}
    for(unsigned i=0;i<2000;i++){memcpy(r,q,n);r[2]=0x81;r[3]=0x80;r[7]=3;size_t z=n+(unsigned)rand()%(sizeof r-n);for(size_t j=n;j<z;j++)r[j]=(unsigned char)rand();(void)nanodns_answer(q,n,r,z,ip);}
    puts("NanoDNS codec: A/CNAME, bounds, malformed replies, question validation and fuzz cases OK");
}
