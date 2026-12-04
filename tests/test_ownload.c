#include "../vendor/vipatch/ownload_layout.h"
#include "../vendor/vipatch/radio_layout.h"
#include <assert.h>
#include <stdio.h>
static void template(uint8_t *code){for(unsigned i=0;i<127;i++){unsigned b;assert(sscanf(OL_HEX+2*i,"%2x",&b)==1);code[i]=(uint8_t)b;}}
static int64_t target(uint8_t *code,uint32_t at,unsigned disp,unsigned end){int32_t d;memcpy(&d,code+disp,4);return (int64_t)at+end+d;}
static void check(uint32_t at){
    static const unsigned disp[]={0x10,0x30,0x3b,0x4d,0x54,0x5a,0x7b},end[]={0x14,0x34,0x3f,0x51,0x58,0x62,0x7f};
    static const uint32_t dest[]={0xe7c54f0,0xe800000,0xe7c54f4,0xe7c54e8,0xe7c54f8,0xe7c54f0,0x8412409};
    uint8_t code[127],saved[127],zero[127]={0};template(code);memcpy(saved,code,127);
    assert(!own_loader_relocate(code,127,at));
    for(unsigned i=0;i<7;i++)assert(target(code,at,disp[i],end[i])==dest[i]);
    assert(code[0x16]==0x75&&code[0x17]==0x5b);
    assert(own_loader_slot_ok(zero,code,127));assert(own_loader_slot_ok(code,code,127));zero[0]=code[0];assert(!own_loader_slot_ok(zero,code,127));
    assert(!own_loader_chain(code,127,at,0x8f6a600));
    assert(code[0x73]==0xe9&&target(code,at,0x74,0x78)==0x8f6a600);
    for(unsigned i=0x78;i<127;i++)assert(code[i]==0x90);
    /* The six other absolute destinations survive the Gyro tail replacement. */
    for(unsigned i=0;i<6;i++)assert(target(code,at,disp[i],end[i])==dest[i]);
    template(code);assert(own_loader_relocate(code,126,at)==-1);assert(!memcmp(code,saved,127));
    assert(own_loader_relocate(code,127,UINT32_MAX)==-1);assert(!memcmp(code,saved,127));
}
int main(void){
    check(OL_TEMPLATE_RVA);check(0x8f69400);
    assert(radio_icon_slot_allowed(RADIO_ICON_FALLBACK,312,0x8f69400,127));
    assert(!radio_icon_slot_allowed(0x8f6a980,312,0,127));
    assert(!radio_icon_slot_allowed(0x8f6ae70,312,0,127));
    assert(!radio_icon_slot_allowed(0x8f69410,312,0x8f69400,127));
    assert(radio_icon_slot_allowed(0x8f69410,312,OL_TEMPLATE_RVA,127));
    assert(!radio_icon_slot_allowed(RADIO_LPZ_TEXT_START-1,312,0,127));
    assert(radio_icon_slot_allowed(RADIO_LPZ_TEXT_START-312,312,0,127));
    assert(radio_icon_slot_allowed(RADIO_LPZ_TEXT_END,312,0,127));
    puts("loader layout: original/fallback, Gyro tail, ownership, LPZ/loader overlap checks OK");
}
