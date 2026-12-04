#!/usr/bin/env python3
"""Run actual loader/icon installers against mocked host memory, never PS5 code."""
from pathlib import Path
import json
import re
import subprocess
root=Path(__file__).resolve().parents[1]
s=(root/"vendor/vipatch/vipatch.c").read_text()
def fn(start):
    begin=s.index(start)
    return s[begin:s.index("\n}",begin)+2]
slots=re.search(r"static const uint32_t RI_IC_AT\[\] = \{.*?\n\};",s,re.S)[0]
relative=re.search(r"static const uint16_t RI_IC_REL\[\] = \{[^}]+\};",s)[0]
prefix=r'''
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
OWN_HEADER
LAYOUT_HEADER
ICON_HEADER
#define MIAMI_RADIO_ONLY 1
#define OL_CAVE OL_TEMPLATE_RVA
#define OL_RADIO_CAVE 0x8f69400u
#define OL_SITE 0x8412402u
#define OL_S 0xe7c54e8u
#define CAP_SITE 0x1f6b340u
#define RI_ICONHOOK_BUILT 0x8f69800u
static const uint64_t g_base=0x400000;
static const uint8_t OL_ORIG[7]={0x83,0xbb,0xb0,0x05,0,0,0};
static const uint8_t IC_NAMES_JMP[8]={0xe9,0xbb,0x80,0x89,0x0c,0x90,0x90,0x90};
static uint32_t g_own_loader_rva,g_ic_at=RI_ICONHOOK_BUILT;
#define RI_ICONHOOK g_ic_at
enum{START=0x8f69000,END=0x8f6c000};
static uint8_t memory[END-START],before[END-START],state[24],pad[7],site[8];
static int drop_code,timeout_mode;static unsigned writes;static int64_t clock_ms;
static void lg(const char *fmt,...){(void)fmt;}
static int64_t now_ms(void){return clock_ms+=100;}
static void usleep(unsigned us){(void)us;}
static int hexb(const char *s,uint8_t *out,int max){int n=0;unsigned v;while(*s&&s[1]&&n<max&&sscanf(s,"%2x",&v)==1){out[n++]=(uint8_t)v;s+=2;}return n;}
static int phys_rw(uint64_t va,void *buffer,size_t n,int wr){
 uint8_t *p;int text=0;
 if(va>=g_base+START&&va<=g_base+END&&n<=g_base+END-va){p=memory+(va-g_base-START);text=1;}
 else if(va==g_base+OL_SITE&&n==7)p=pad;
 else if(va==g_base+CAP_SITE&&n==8)p=site;
 else if(va>=g_base+OL_S&&va<=g_base+OL_S+24&&n<=g_base+OL_S+24-va)p=state+(va-g_base-OL_S);
 else return -1;
 if(!wr){memcpy(buffer,p,n);return 0;}
 writes++;if(drop_code&&text)return 0;memcpy(p,buffer,n);
 if(va==g_base+OL_SITE&&pad[0]==0xe9&&!timeout_mode){
  int32_t d;memcpy(&d,pad+1,4);int64_t to=(int64_t)OL_SITE+5+d;uint32_t req;memcpy(&req,state+8,4);
  if((to==OL_CAVE||to==OL_RADIO_CAVE)&&req==1){req=2;uint64_t res=0xec00000;memcpy(state+8,&req,4);memcpy(state+16,&res,8);}
 }
 return 0;
}
'''
for key,name in [("OWN_HEADER","ownload_layout.h"),("LAYOUT_HEADER","radio_layout.h"),("ICON_HEADER","ri_iconhook.h")]:
    prefix=prefix.replace(key,"#include "+json.dumps(str(root/"vendor/vipatch"/name)))
functions="\n".join(fn(n) for n in ["static int own_load(","static void ic_cave_at(","static int ic_slot_allowed(","static int ic_prepare_hook(","static void ic_site_back(","static int ic_site_hook("])
suffix=r'''
static void reset(void){memset(memory,0,sizeof memory);memset(state,0,24);memcpy(pad,OL_ORIG,7);memcpy(site,IC_NAMES_JMP,8);g_own_loader_rva=0;g_ic_at=RI_ICONHOOK_BUILT;writes=0;drop_code=timeout_mode=0;clock_ms=0;memset(memory+RADIO_LPZ_TEXT_START-START,0xa5,RADIO_LPZ_TEXT_END-RADIO_LPZ_TEXT_START);}
static void jump_pad(uint32_t to){int32_t d=(int32_t)((int64_t)to-OL_SITE-5);pad[0]=0xe9;memcpy(pad+1,&d,4);pad[5]=pad[6]=0x90;}
static int64_t dest(const uint8_t *code,uint32_t at,unsigned disp,unsigned end){int32_t d;memcpy(&d,code+disp,4);return (int64_t)at+end+d;}
static void loader_case(int occupied,int gyro){
 reset();if(occupied)memset(memory+OL_CAVE-START,0x53,127);if(gyro)jump_pad(0x8f69700);uint8_t original_pad[7];memcpy(original_pad,pad,7);memcpy(before,memory,sizeof memory);
 uint64_t result=0;assert(!own_load(g_base,0x1234,7,&result));assert(result==0xec00000);assert(!memcmp(pad,original_pad,7));
 uint32_t at=occupied?OL_RADIO_CAVE:OL_CAVE;assert(g_own_loader_rva==at);uint8_t *code=memory+at-START;
 if(gyro)assert(code[0x73]==0xe9&&dest(code,at,0x74,0x78)==0x8f69700);else assert(dest(code,at,0x7b,0x7f)==OL_SITE+7);
 for(unsigned i=0;i<sizeof memory;i++)if(i<at-START||i>=at-START+127)assert(memory[i]==before[i]);
 assert(!own_load(g_base,0x1234,7,&result));assert(!memcmp(pad,original_pad,7));
}
static void icon_targets(uint32_t at){
 static const unsigned d[]={0x17,0x27,0x5a,0x6a,0x70,0x86,0x92,0x99,0xb1,0xdb,0xf1,0x10b,0x113,0x11a,0x11f,0x126,0x12e};
 static const unsigned e[]={0x1b,0x2b,0x5e,0x6e,0x78,0x8a,0x96,0x9d,0xb5,0xdf,0xf5,0x10f,0x117,0x11e,0x123,0x12a,0x136};
 static const uint32_t t[]={0xe804e50,0xe804e50,0x8ee1900,0xe804e58,0xe804e54,0xe804e50,0xe804e68,0xe804e58,0xe804e60,0xe804e54,0xe804e54,0xe803400,0xe804e60,0xe804e58,0x8ef1290,0xe804e70,0xe804e54};
 uint8_t c[312];ic_cave_at(at,c);for(unsigned i=0;i<17;i++)assert(dest(c,at,d[i],e[i])==t[i]);assert(dest(c,at,0xc9,0xcd)==(int64_t)at+0x10f);
}
int main(void){
 for(int i=0;i<2;i++)for(int j=0;j<2;j++)loader_case(i,j);
 uint64_t r=0;reset();jump_pad(OL_CAVE);assert(own_load(g_base,1,7,&r)==-1&&!writes);
 reset();memset(pad,0xcc,7);assert(own_load(g_base,1,7,&r)==-1&&!writes);
 reset();memset(memory+OL_CAVE-START,0x53,127);memset(memory+OL_RADIO_CAVE-START,0x77,127);assert(own_load(g_base,1,7,&r)==-1&&!writes);
 reset();state[0]=1;assert(own_load(g_base,1,7,&r)==-1&&!writes);
 reset();drop_code=1;assert(own_load(g_base,1,7,&r)==-1);assert(!memcmp(pad,OL_ORIG,7));
 reset();timeout_mode=1;jump_pad(0x8f69700);uint8_t old[7];memcpy(old,pad,7);assert(own_load(g_base,1,7,&r)==-1);assert(!memcmp(pad,old,7));uint32_t req;memcpy(&req,state+8,4);assert(!req);
 for(unsigned i=0;i<sizeof RI_IC_AT/sizeof RI_IC_AT[0];i++)icon_targets(RI_IC_AT[i]);
 reset();g_own_loader_rva=OL_RADIO_CAVE;memset(memory+OL_RADIO_CAVE-START,0x55,127);memset(memory+RI_ICONHOOK_BUILT-START,0x66,312);memcpy(before,memory,sizeof memory);
 assert(!ic_prepare_hook());assert(g_ic_at==RADIO_ICON_FALLBACK);
 for(unsigned i=0;i<sizeof memory;i++)if(i<RADIO_ICON_FALLBACK-START||i>=RADIO_ICON_FALLBACK-START+312)assert(memory[i]==before[i]);
 unsigned count=writes;assert(!ic_prepare_hook()&&writes==count);assert(!ic_site_hook());ic_site_back();assert(!memcmp(site,IC_NAMES_JMP,8));
 /* Neither existing exact code nor an empty slot inside LPZ may be selected. */
 memset(memory+RADIO_ICON_FALLBACK-START,0x77,312);uint8_t c[312];ic_cave_at(0x8f6a980,c);memcpy(memory+0x8f6a980-START,c,312);count=writes;assert(ic_prepare_hook()==-1&&writes==count);
 memset(memory+0x8f6a980-START,0,312);assert(ic_prepare_hook()==-1&&writes==count);
 reset();g_own_loader_rva=OL_CAVE;assert(!ic_prepare_hook());assert(g_ic_at==0x8f69410); /* preserve upstream's preferred free slot */
 reset();g_own_loader_rva=OL_RADIO_CAVE;memset(memory+RI_ICONHOOK_BUILT-START,0x66,312);memory[RADIO_ICON_FALLBACK-START-1]=1;assert(ic_prepare_hook()==-1); /* margin guard */
 reset();g_own_loader_rva=OL_RADIO_CAVE;memset(memory+RI_ICONHOOK_BUILT-START,0x66,312);drop_code=1;assert(ic_prepare_hook()==-1);assert(!memcmp(site,IC_NAMES_JMP,8));
 puts("patch installers: original/fallback + Gyro restoration, timeout/failures, 17 icon targets, LPZ exact/empty exclusion and slot margins OK");
}
'''
build=root/"build";build.mkdir(exist_ok=True)
out=build/"test-patch-install.c";out.write_text(prefix+slots+"\n"+relative+"\n"+functions+suffix);exe=build/"test-patch-install"
subprocess.run(["cc","-std=c11","-Wall","-Wextra","-Werror","-g","-fsanitize=address,undefined",str(out),"-o",str(exe)],check=True)
subprocess.run([str(exe)],check=True)
