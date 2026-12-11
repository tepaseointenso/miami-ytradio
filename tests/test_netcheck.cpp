// vi-ytm 2.1: host checks for netcheck (real lookups on this Mac: the YouTube names must resolve here)
#include "netcheck.h"
#include <cstdio>
int main(){int bad=0;
 auto t=[&](bool c,const char*w){if(!c){printf("FAIL %s\n",w);bad++;}};
 t(net_sinkhole(0),"0.0.0.0");t(net_sinkhole(0x7f000001),"127.0.0.1");t(net_sinkhole(0xC0A83265),"192.168.50.101");t(!net_sinkhole(0x8EFA0B2E),"142.250.11.46");
 NetCheck n=net_check();t(n.kind==NetCheck::ok,"youtube resolves on this Mac");
 n=net_check_hosts({{"www.youtube.com","youtube.com"},{"blocked.invalid","googlevideo.com"},{"localhost","ytimg.com"}},{"www.cloudflare.com"});
 t(n.kind==NetCheck::dns_blocked&&n.blocked.size()==2&&n.blocked[0]=="googlevideo.com"&&n.blocked[1]=="ytimg.com","blocked list");
 n=net_check_hosts({{"a.invalid","youtube.com"},{"b.invalid","googlevideo.com"}},{"c.invalid"});t(n.kind==NetCheck::offline,"offline");
 n=net_check_hosts({{"a.invalid","youtube.com"}},{"www.cloudflare.com"});t(n.kind==NetCheck::dns_blocked,"nxdomain while online = blocked");
 printf(bad?"%d FAILED\n":"all ok\n",bad);return bad!=0;}
