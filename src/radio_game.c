/* Radio-only adapter. Upstream patch groups are compiled but only gCRG is applied. */
#include "lang.h"
#include <pthread.h>
#define main vipatch_original_main_unused
#include "../vendor/vipatch/vipatch.c"
#undef main
#include <pthread.h>
#include "radio_game.h"
#include <sys/stat.h>
#include <unistd.h>
#include "namehook.h"
void radio_shuffle_shown(int on){g_tt_shuffle=on?1:0;}   /* the wheel line under the artist (ri_tt) */
void radio_volume_shown(int v){g_tt_vol=v;}              /* low / medium / high on the same line */
static pthread_mutex_t radio_mutex=PTHREAD_MUTEX_INITIALIZER;
static int radio_attached;
static int name_ready;
struct stream_ring {uint64_t mallocfn,ring;uint32_t w,r,target,clock;float gain;uint32_t have,lock,magic;uint32_t calls,hits,under,allocs,flushreq,flushseen,frames,lastch;};
static int ring_read(struct stream_ring *s){return radio_attached&&g_pid>0&&!kernel_proc_copyout(g_pid,(intptr_t)(g_base+RI_ST),s,sizeof *s)&&s->magic==RI_MAGIC&&s->ring;}
/* The ring is game heap from malloc: pages the game has not touched yet have no physical page, so phys_rw (page-table
   walk) fails there: game_wr (vipatch.c) writes through the page tables and falls back to proc copyin for those. */
static int ring_write(uint64_t va,const void *src,size_t n){
#ifdef WTRACK
 wtrack(va,n);
#endif
 return game_wr(va,src,n);
}
/* Guard after the ring (ri_cave.h allocates 4 KB more than the cave uses): filled with 0xA5 once per ring, checked every
   second. Something writing past the ring's end lands here instead of the game's heap; the log says when and what. */
#define RING_END 0x40C00u
#define GUARD_N  0x1000u
static uint64_t guard_ring;static int guard_hits;
static void ring_guard(void){
 struct stream_ring s;static uint8_t pat[GUARD_N],now[GUARD_N];if(!pat[0])memset(pat,0xA5,sizeof pat);
 if(!ring_read(&s))return;
 if(s.ring!=guard_ring){if(!game_wr(s.ring+RING_END,pat,GUARD_N)){guard_ring=s.ring;lg("radio ring guard: ring %llx, guard %llx..%llx filled",(unsigned long long)s.ring,(unsigned long long)(s.ring+RING_END),(unsigned long long)(s.ring+RING_END+GUARD_N));}return;}
 if(kernel_proc_copyout(g_pid,(intptr_t)(s.ring+RING_END),now,GUARD_N)||!memcmp(now,pat,GUARD_N))return;
 size_t a=0,b=GUARD_N;while(a<GUARD_N&&now[a]==0xA5)a++;while(b>a&&now[b-1]==0xA5)b--;
 if(guard_hits++<20){char hx[3*32+1]={0};for(size_t i=0;i<32&&a+i<b;i++)sprintf(hx+3*i,"%02x ",now[a+i]);
  lg("radio ring guard: written past the ring: +%zx..+%zx after its end (w %u r %u flush %u/%u): %s",a,b,s.w,s.r,s.flushreq,s.flushseen,hx);}
 game_wr(s.ring+RING_END,pat,GUARD_N);
}
static int ring_fail_logged;
/* vi-ytm 1.0.6 (issue #13): once a minute while the music plays, one line with the state of the audio path: ring
   write / read positions, blocks played, gaps (under), calls / hits of the game's wave player, wave players of the
   station in the last tick (RIX: last, ticks with more than one, max), the gain and live-radio idle. A strange sound
   can then be matched with what the audio path was doing at that moment. */
static void audio_diag(int64_t t);
static int64_t push_wait,push_gap,push_last;
#define QUEUE_FRAMES 24000u   /* vi-ytm 2.1: 0.5 s queued (was 0.3): the game under load */
/* Live radio (vi-ytm 1.0.6): the game only runs the station's wave player while someone hears it (a car or headphones
   tuned to it), so the ring stayed full and the song waited, paused, for the next time you got in a car. Now, when the
   ring is full and the game hasn't read from it for a second, the music goes on without anyone listening: the decoded
   audio is dropped at real-time speed (48 frames a ms), and what was queued is dropped too (flush), so tuning back in
   lands in the middle of the song like on a real radio. The game's pause menu stops it (as the game's own radios). */
static uint32_t idle_r;static int64_t idle_seen,idle_t;static int idle_on,idle_logged;static size_t idle_credit;
static void audio_diag(int64_t t){
 static int64_t next;static uint32_t last_frames,last_under;if(t<next)return;next=t+60000;
 struct stream_ring st;uint32_t rix[4]={0};if(!ring_read(&st))return;rc_rd(g_base+0xE802C80u,rix,16);
 {static const uint32_t z=0;game_wr(g_base+0xE802C8Cu,&z,4);}   /* max: of this minute */
 if(st.frames==last_frames&&!idle_on)return;   /* nothing played since the last line */
 lg("audio: w %u r %u blocks %u (+%u) under %u (+%u) calls %u hits %u players last %u doubled %u max %u gain %.6f idle %d; longest wait for the lock %lld ms, between writes %lld ms",
    st.w,st.r,st.frames,st.frames-last_frames,st.under,st.under-last_under,st.calls,st.hits,rix[1],rix[2],rix[3],(double)st.gain,idle_on,(long long)push_wait,(long long)push_gap);
 push_wait=push_gap=0;
 last_frames=st.frames;last_under=st.under;
}
/* vi-ytm 2.1: the minute's line is too slow to show what happens when a strange sound starts: a line at once when the
   number of wave players changes or the queue runs dry (at most one a second, 300 a game) */
static void audio_watch(int64_t t){
 static int64_t next;static uint32_t was_n,was_under;static int lines,pid;
 if(pid!=g_pid){pid=g_pid;lines=0;was_n=was_under=0;}
 if(t<next||lines>=300)return;
 struct stream_ring st;uint32_t rix[4]={0};if(!ring_read(&st)||rc_rd(g_base+0xE802C80u,rix,16))return;
 if(st.under<was_under)was_under=st.under;
 if(rix[1]==was_n&&st.under-was_under<20)return;
 lg("audio now: players %u (was %u), under +%u, queued %u, %s, channels %u",rix[1],was_n,st.under-was_under,st.w-st.r,st.have?"playing":"silent",st.lastch);
 was_n=rix[1];was_under=st.under;lines++;next=t+1000;
}
/* vi-ytm 2.1: is someone hearing the station (a car or headphones tuned to it)? The game only runs its wave player then,
   also while the radio is paused: its block count moves. Looked at once a second; the phone app's card follows it. */
static int64_t heard_t;
static void heard_tick(int64_t t){static uint32_t was;static int pid;struct stream_ring st;if(!ring_read(&st))return;
 if(pid==g_pid&&st.hits!=was)__atomic_store_n(&heard_t,t,__ATOMIC_RELAXED);
 pid=g_pid;was=st.hits;}
int radio_heard(void){int64_t h=__atomic_load_n(&heard_t,__ATOMIC_RELAXED);return h&&now_ms()-h<2500;}
static size_t radio_idle_take(const struct stream_ring *s,size_t frames){
 int64_t t=now_ms();
 if(s->r!=idle_r||!idle_seen){idle_r=s->r;idle_seen=t;idle_on=0;return 0;}
 if(t-idle_seen<1000)return 0;
 if(!idle_on){idle_on=1;idle_t=t;idle_credit=0;uint32_t req=s->flushreq+1;game_wr(g_base+RI_ST+0x40,&req,4);
  if(idle_logged<20){idle_logged++;lg("Radio: nobody listening: the song goes on without the game (live radio)");}return 0;}
 uint8_t tf[2]={0};int paused=!rc_rd(g_base+RVA_TIMEFLAGS,tf,2)&&tf[1];
 if(!paused){idle_credit+=(size_t)(t-idle_t)*48;if(idle_credit>48000)idle_credit=48000;}
 idle_t=t;
 size_t take=idle_credit<frames?idle_credit:frames;idle_credit-=take;return take;
}
static int64_t title_t;static size_t title_frames;static char title_last[192];   /* when the song title last changed; frames pushed since */
int radio_pcm_push(const int16_t *pcm,size_t frames){
 int64_t t0=now_ms();pthread_mutex_lock(&radio_mutex);struct stream_ring s;int n=-1;
 {int64_t t1=now_ms();if(t1-t0>push_wait)push_wait=t1-t0;if(push_last&&t1-push_last>push_gap&&t1-push_last<10000)push_gap=t1-push_last;push_last=t1;}
 if(!title_frames&&lv_hold(now_ms(),title_t)){pthread_mutex_unlock(&radio_mutex);return 0;}   /* the label hop's silence before the song, not in it */
 if(ring_read(&s)){
  uint32_t q=s.w-s.r;
  if(q>65536){uint32_t w=s.r;if(!phys_rw(g_base+RI_ST+0x10,&w,4,1)){lg("radio ring: w %u r %u out of step: restarted at the read position",s.w,s.r);s.w=w;q=0;}}
  if(q<QUEUE_FRAMES){if(idle_on){idle_on=0;if(idle_logged<20){idle_logged++;lg("Radio: listened to again: back to the ring");}}idle_seen=0;size_t take=QUEUE_FRAMES-q;if(take>frames)take=frames;uint32_t at=s.w&65535,first=65536-at;if(first>take)first=(uint32_t)take;
   if(!ring_write(s.ring+0xc00+(uint64_t)at*4,pcm,(size_t)first*4)&&
     (first==take||!ring_write(s.ring+0xc00,pcm+first*2,(take-first)*4))){
      uint32_t w=s.w+(uint32_t)take;if(!phys_rw(g_base+RI_ST+0x10,&w,4,1)){n=(int)take;title_frames+=take;}
   }else if(ring_fail_logged++<5)lg("radio ring: PCM write failed at ring %llx frame %u (%zu frames)",(unsigned long long)s.ring,at,take);
  }else{n=(int)radio_idle_take(&s,frames);title_frames+=(size_t)n;}
 }
 pthread_mutex_unlock(&radio_mutex);return n;
}
/* Before the process ends (a newer instance asked it to quit): wait until no game read or write is in progress and keep
   the lock, so _exit never cuts a kernel copy into the game in half (two kernel panics after a live replace). */
void radio_game_quiesce(void){pthread_mutex_lock(&radio_mutex);}
void radio_pcm_flush(void){pthread_mutex_lock(&radio_mutex);struct stream_ring s;if(ring_read(&s)){uint32_t req=s.flushreq+1;game_wr(g_base+RI_ST+0x40,&req,4);}pthread_mutex_unlock(&radio_mutex);}
void radio_volume(int v){if(v<0)v=0;if(v>200)v=200;float gain=(float)v/100/32768;pthread_mutex_lock(&radio_mutex);static float last;static int64_t at;int64_t t=now_ms();
 if(radio_attached&&(gain!=last||t-at>=500)){if(!game_wr(g_base+RI_ST+0x20,&gain,4)){last=gain;at=t;}}pthread_mutex_unlock(&radio_mutex);}
static char radio_station[160];static int text_dirty=1;   /* the game does not hold the last title set */
void radio_notify(const char *text){notify_t n;memset(&n,0,sizeof n);snprintf(n.msg,sizeof n.msg,"%s",text?text:"");lg("NOTE %s",n.msg);sceKernelSendNotificationRequest(0,&n,sizeof n,0);}
void radio_station_name(const char *name){pthread_mutex_lock(&radio_mutex);snprintf(radio_station,sizeof radio_station,"%s",name?name:"");if(radio_attached)phys_rw(g_base+RI_STN,radio_station,strlen(radio_station)+1,1);pthread_mutex_unlock(&radio_mutex);}
void radio_track_title(const char *title,const char *artist){char text[192],art[192];snprintf(text,sizeof text,"%s",title?title:"");snprintf(art,sizeof art,"%s",artist?artist:"");pthread_mutex_lock(&radio_mutex);if(strcmp(text,title_last)){snprintf(title_last,sizeof title_last,"%s",text);title_t=now_ms();title_frames=0;text_dirty=1;}
 /* called after every block of music: the same words go to the game again twice a second at most (vi-ytm 2.1) */
 static char art_last[192];static int64_t at;int64_t t=now_ms();int same=!text_dirty&&!strcmp(art,art_last)&&t-at<500;
 if(radio_attached&&!same){phys_rw(g_base+RI_STN,radio_station,strlen(radio_station)+1,1);phys_rw(g_base+RI_ART,art,strlen(art)+1,1);phys_rw(g_base+RI_STG,text,strlen(text)+1,1);snprintf(art_last,sizeof art_last,"%s",art);at=t;text_dirty=0;}pthread_mutex_unlock(&radio_mutex);}
/* R2 / L2 preview: the chosen song's name for the wheel while the current song goes on playing. Not a song change for the
   live label's hold (title_t / title_frames untouched), so the current song is not cut while the label hops. */
void radio_track_preview(const char *title,const char *artist){char text[192],art[192];snprintf(text,sizeof text,"%s",title?title:"");snprintf(art,sizeof art,"%s",artist?artist:"");pthread_mutex_lock(&radio_mutex);snprintf(title_last,sizeof title_last,"%s",text);text_dirty=1;if(radio_attached){phys_rw(g_base+RI_ART,art,strlen(art)+1,1);phys_rw(g_base+RI_STG,text,strlen(text)+1,1);}pthread_mutex_unlock(&radio_mutex);}
int radio_game_diag(char *out,size_t cap){pthread_mutex_lock(&radio_mutex);struct stream_ring s;int ok=ring_read(&s);if(!ok)memset(&s,0,sizeof s);
 int n=snprintf(out,cap,"{\"attached\":%d,\"own\":%d,\"rc_state\":%d,\"inject\":%d,\"station\":\"%llx\",\"target\":%u,\"name_hook\":%d,\"ring\":\"%llx\",\"w\":%u,\"r\":%u,\"calls\":%u,\"hits\":%u,\"under\":%u,\"allocs\":%u,\"frames\":%u}",
  radio_attached,g_own,g_rc_state,g_ri,(unsigned long long)g_ri_st,g_ri_target,name_ready,(unsigned long long)s.ring,s.w,s.r,s.calls,s.hits,s.under,s.allocs,s.frames);
 pthread_mutex_unlock(&radio_mutex);return n;}
int radio_game_status(uint32_t v[8]){pthread_mutex_lock(&radio_mutex);struct stream_ring s;int ok=ring_read(&s);memset(v,0,32);if(ok){v[0]=s.w;v[1]=s.r;v[2]=s.target;v[3]=s.calls;v[4]=s.hits;v[5]=s.under;v[6]=s.frames;v[7]=(uint32_t)g_pid;}pthread_mutex_unlock(&radio_mutex);return ok;}
/* Name: hook the names lookup for key 0xFD094486, record the game's real text object (CAP_RES) and let VI-Patch's
   ri_label swap its string pointer to "Custom~n~<song>". An older build of this payload pointed the site at 0xE803000
   (a fake text object the wheel did not draw); that jump is replaced by the new one. */
#define NAME_CAVE     0xE803400u
#define NAME_CAVE_OLD 0xE803000u
#define NAME_SITE     0x1F6B340u
/* vi-ytm 2.1: FGNG (its settings tab) and VI-Patch hook the same lookup with a jump of their own. The radio then goes in
   front: its cave ends with a jump to their code instead of the game's first instructions, and they go on to the game.
   NAME_CHAIN keeps their address, for a newer radio sent to the same game. */
#define NAME_CHAIN    0xE805F08u
static void name_jmp(uint8_t j[8],uint32_t cave){int32_t rel=(int32_t)(cave-(NAME_SITE+5));j[0]=0xe9;memcpy(j+1,&rel,4);j[5]=j[6]=j[7]=0x90;}
static int name_install(void){
 const uint64_t cave=g_base+NAME_CAVE,site=g_base+NAME_SITE;
 {static const uint64_t z0=0;phys_rw(g_base+0xE805F00u,(void*)&z0,8,1);}   /* game language object: a new game looks it up again */
 static const uint8_t orig[8]={0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56};
 uint8_t cur[8],jmp[8],old_jmp[8];name_jmp(jmp,NAME_CAVE);name_jmp(old_jmp,NAME_CAVE_OLD);
 static uint8_t code[sizeof NAME_CODE];memcpy(code,NAME_CODE,sizeof code);uint8_t under[8];memcpy(under,orig,8);uint64_t chain=0;
 if(phys_rw(site,cur,8,0)){lg("radio name: lookup site unreadable");return 0;}
 if(!memcmp(cur,jmp,8))phys_rw(g_base+NAME_CHAIN,&chain,8,0);
 else if(memcmp(cur,orig,8)&&memcmp(cur,old_jmp,8)&&cur[0]==0xe9){int32_t rel;memcpy(&rel,cur+1,4);chain=(uint64_t)(int64_t)((int64_t)NAME_SITE+5+rel);}
 if(chain){
  uint8_t first=0;size_t at=sizeof code-13;   /* the cave's end: the game's 8 bytes and the jump back */
  if(chain<0x1000||chain>=0x8F6C000u||phys_rw(g_base+chain,&first,1,0)||!first||first==0xcc||memcmp(code+at,orig,8)||code[at+8]!=0xe9){lg("radio name: lookup jumps to %llx: not followed, left alone",(unsigned long long)chain);return 0;}
  int32_t rel=(int32_t)((int64_t)chain-(int64_t)(NAME_CAVE+at+5));code[at]=0xe9;memcpy(code+at+1,&rel,4);memset(code+at+5,0x90,8);
  rel=(int32_t)((int64_t)chain-(int64_t)(NAME_SITE+5));under[0]=0xe9;memcpy(under+1,&rel,4);under[5]=under[6]=under[7]=0x90;
  lg("radio name: another mod's hook at %llx: the radio goes in front of it",(unsigned long long)chain);
 }else if(memcmp(cur,orig,8)&&memcmp(cur,jmp,8)&&memcmp(cur,old_jmp,8)){lg("radio name: lookup occupied by another patch; left alone");return 0;}
 uint8_t have[sizeof NAME_CODE];if(phys_rw(cave,have,sizeof have,0)){lg("radio name: cave unreadable");return 0;}
 if(memcmp(have,code,sizeof have)){
  if(!memcmp(cur,jmp,8)){
   /* an older hook of ours in our own block (a newer payload sent with the game running): the site goes back to the
      game's code first, so no thread is inside the cave while it is rewritten */
   if(phys_rw(site,under,8,1)){lg("radio name: site write failed");return 0;}
   usleep(200000);
   if(phys_rw(cave,code,sizeof code,1)){lg("radio name: cave write failed");return 0;}
   memcpy(cur,under,8);lg("radio name: older hook in the game: replaced");
  }else{
  for(size_t i=0;i<sizeof have;i++)if(have[i]){lg("radio name: cave %x not free: left alone",NAME_CAVE);return 0;}
  if(phys_rw(cave,code,sizeof code,1)){lg("radio name: cave write failed");return 0;}
  }
 }
 if(memcmp(cur,jmp,8)){static const uint8_t z[0x10];phys_rw(g_base+CAP_RES,(void*)z,sizeof z,1);if(phys_rw(g_base+NAME_CHAIN,&chain,8,1)||phys_rw(site,jmp,8,1)){lg("radio name: site write failed");return 0;}}
 g_rc_cap=2;lg("radio name: real text object capture on (site %x -> %x)%s",NAME_SITE,NAME_CAVE,memcmp(cur,old_jmp,8)?"":", old fake-object hook replaced");return 1;
}
/* First wheel view: the object is usually at the same VA every launch (lowbit); fill the slot if it is that object. */
static void name_prefill(void){
 static int64_t next;uint64_t obj=0,vt=0,str=0;char tail[20]={0};
 if(now_ms()<next||phys_rw(g_base+CAP_RES,&obj,8,0)||obj)return;next=now_ms()+2000;
 if(!rc_rd(RI_LBL_OBJ,&vt,8)&&vt==g_base+0xA7B7D20u-0x400000u&&!rc_rd(RI_LBL_OBJ+8,&str,8)&&str&&!rc_rd(str+7,tail,19)&&!memcmp(tail,"illy Mud Club Radio",19)){
  uint64_t o=RI_LBL_OBJ;phys_rw(g_base+CAP_RES,&o,8,1);lg("radio name: text object %llx found before the first wheel view",(unsigned long long)o);}
}
static int radio_patches_active(void){
 for(unsigned i=0;i<sizeof gCRG/sizeof gCRG[0];i++){
  const struct pline *p=&gCRG[i];
  if(p->rva==NOTRACK_SITE){uint8_t b[7];if(!phys_rw(g_base+p->rva,b,7,0)&&!memcmp(b,RI_BLANK_JMP,7))continue;}
  uint8_t want[2048],got[2048];if(p->n>2048)return 0;hexb(p->new_,want,sizeof want);
  if(phys_rw(g_base+p->rva,got,p->n,0)||memcmp(want,got,p->n)){lg("radio reattach: patch at %x is not ours",p->rva);return 0;}
 }
 return 1;
}
/* Game language (vi-ytm 2.0.1): the names hook records the game's text object for the wheel's "Vehicle" label (key
   0x9AB3B1B1) at LANG_OBJ. Its words say the language the game is set to, which may differ from the console's: "Vehículo"
   = Spanish (Spain and Latin America), any other text = English. Until the game has looked that text up (the radio wheel
   opened once), and in a game left before that, the console's language stays (lang.c). */
#define LANG_OBJ 0xE805F00u
static void game_lang_tick(void){
 uint64_t obj=0,vt=0,str=0;char t[24]={0};
 if(phys_rw(g_base+LANG_OBJ,&obj,8,0)||!obj||rc_rd(obj,&vt,8)||vt!=g_base+0xA7B7D20u-0x400000u||rc_rd(obj+8,&str,8)||!str||rc_rd(str,t,sizeof t-1)||!t[0])return;
 int es=!strncmp(t,"Veh\xc3\xad",5);
 if(es!=ui_game_es){ui_game_es=es;lg("game language: %s (wheel text \"%s\")",es?"Spanish":"English",t);}
}
void *radio_game_run(void *unused){
 (void)unused;g_log=fopen(DIR_ "/payload.log","w");lg("Miami YTRadio native radio-only adapter; firmware %08x",kernel_get_fw_version());
 for(unsigned i=0;i<sizeof GROUPS/sizeof GROUPS[0];i++)g_on[i]=!strcmp(GROUPS[i].name,"Custom radio");
 for(;;){pid_t pid=find_game();if(pid<=0){usleep(500000);continue;}
  pthread_mutex_lock(&radio_mutex);g_pid=pid;g_base=eboot_base(pid);g_cr3=game_cr3(pid);g_game=1;radio_attached=0;
  g_rc_state=0;g_rc_stable=0;g_rc_obj=0;g_rc_play=0;g_rc_cap=0;g_ri=0;g_ri_st=0;g_ri_target=0xffff;g_ri_blank=0;g_lbl_obj=0;g_lbl_orig=0;g_lbl_last[0]=0;g_lbl_pre=0;g_lbl_on=0;g_tt_ok=0;memset(g_tt_keys,0,sizeof g_tt_keys);g_tt_objv[0]=g_tt_objv[1]=0;g_tt_entry=0;g_tt_base=0;guard_ring=0;guard_hits=0;g_lbl_pend[0]=0;g_tt_pend[0][0]=g_tt_pend[1][0]=0;ic_reset();g_rbm_dirty=1;memset(g_rbm,0,sizeof g_rbm);lv_reset();g_own_pending=0;
  int supported=g_base==0x400000&&g_cr3;int ready=0;
  if(!supported)lg("radio-only attach pid %d base %llx: not the supported game build, radio off",pid,(unsigned long long)g_base);
  pthread_mutex_unlock(&radio_mutex);
  /* The own block is made through the game's pad thread: only once the game has finished starting, retried every 3 s; a
     payload started before the game no longer gives up on this launch. "Finished starting" as VI-Patch's own_tick has it:
     timecycle modifier table filled and the same count on two reads running, plus the radio object with its full station
     list. Made earlier (station list only), while the game still maps memory as it loads, kernel_mprotect could miss the
     block (console, 2026-12-03: mprotect -1, radio off that launch). */
  int64_t next_try=0;int tries=0,own_fails=0,last_mods=-1;
  while(supported&&!ready&&find_game()==pid){
   if(now_ms()<next_try){usleep(200000);continue;}next_try=now_ms()+3000;
   uint64_t obj=0;uint32_t count=0;
   pthread_mutex_lock(&radio_mutex);
   struct cf_mem cm={cf_prd,cf_pwr,NULL,g_base};int mods=cf_mods_count(&cm),stable=mods>0&&mods==last_mods;last_mods=mods;
   if(stable&&!phys_rw(g_base+0xDCEC6C0u,&obj,8,0)&&obj&&!phys_rw(obj+0x840,&count,4,0)&&count>=100&&count<=255){
    int own=own_ensure(pid,g_base);
    if(own>0){struct pgroup g={"Custom radio",0,sizeof gCRG/sizeof gCRG[0],gCRG};int st=group_state(g_base,&g);
     ready=st==S_DONE||radio_patches_active()||(st==S_ORIG&&!apply_group(g_base,&g));
     lg("radio-only attach pid %d base %llx stations %u group state %d ready %d",pid,(unsigned long long)g_base,count,st,ready);
     if(!ready){supported=0;   /* vi-ytm 1.0.6 (issue #12): say it on screen, not only in the log */
      radio_notify(L("Miami YTRadio: esta versión del juego aún no es compatible (necesita la 01.002.001) u otro parche cambió el mismo sitio: radio apagada.","Miami YTRadio: this game version is not supported yet (needs 01.002.001) or another patch changed the same place: radio off."));}
    }else{
     /* vi-ytm 2.1: one failed try (another mod busy at the same place, the game slow to answer) turned the radio off for
        the whole game without a word. Now 6 tries, 10 s apart, while the block is not in the game yet (one that is
        there but failed its test is never used), then a notification. */
     uint8_t in;int made=!phys_rw(g_base+OWN_RVA,&in,1,0);
     if(own==0&&!made&&++own_fails<6){lg("radio-only attach: own block not available: try %d of 6 in 10 s",own_fails+1);next_try=now_ms()+10000;}
     else if(own==0||++tries>40){lg("radio-only attach: own block not available (%d): radio off this launch",own);supported=0;
      radio_notify(L("Miami YTRadio: otro mod ocupa el sitio que necesita la radio: apagada en esta partida. Envía la radio antes que los otros mods y vuelve a abrir el juego.","Miami YTRadio: another mod is using the place the radio needs: off for this game. Send the radio before the other mods and open the game again."));}
    }
   }
   /* a payload replaced or a game state left mid-hop by an older build: the hop station's song line back (the station
      bitmap is rewritten from zero by rbm_sync: only Custom plays our song) */
   if(ready){uint64_t z=0;phys_rw(g_base+RI_BLANK_HOP,&z,8,1);}
   radio_attached=ready;name_ready=ready?name_install():0;text_dirty=1;
   pthread_mutex_unlock(&radio_mutex);
  }
  int64_t slow=0,fast=0,icon_t=0;
  while(find_game()==pid){pthread_mutex_lock(&radio_mutex);if(ready){int64_t t=now_ms();if(t>=slow){slow=t+1000;rc_tick();ring_guard();audio_diag(t);heard_tick(t);game_lang_tick();}if(t>=fast){fast=t+250;rc_fast();audio_watch(t);}rc_pad();if(name_ready&&g_rc_state==2&&g_ri==1){name_prefill();ri_label();ri_tt();lv_tick();if(t>=icon_t){icon_t=t+250;ri_icon();}ic_follow();}}pthread_mutex_unlock(&radio_mutex);usleep(50000);}
  pthread_mutex_lock(&radio_mutex);radio_attached=0;g_game=0;g_pid=-1;g_own=0;g_cr3=0;g_proc=0;pthread_mutex_unlock(&radio_mutex);   /* vi-ytm 1.0.5: never walk the closed game's page tables */
 }
 return NULL;
}
