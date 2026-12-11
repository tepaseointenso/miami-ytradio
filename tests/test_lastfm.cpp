// vi-ytm 2.1: host checks for the Last.fm module (MD5 for api_sig, title clean-up, the queue rules without a network)
#include "lastfm.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>
static int bad=0;
static void eq(const std::string &got,const std::string &want,const char *what){if(got!=want){printf("FAIL %s: got \"%s\" want \"%s\"\n",what,got.c_str(),want.c_str());bad++;}}
int main(){
 eq(lastfm_md5_hex(""),"d41d8cd98f00b204e9800998ecf8427e","md5 empty");
 eq(lastfm_md5_hex("abc"),"900150983cd24fb0d6963f7d28e17f72","md5 abc");
 eq(lastfm_md5_hex("The quick brown fox jumps over the lazy dog"),"9e107d9d372bb6826bd81d3542a419d6","md5 fox");
 eq(lastfm_md5_hex(std::string(1000,'a')),"cabe45dcc9ae5b66ba86600cca6b8ba8","md5 1000a");
 eq(lastfm_md5_hex("canción ñ"),std::string(getenv("MD5_UTF8")?getenv("MD5_UTF8"):""),"md5 utf8");
 eq(lastfm_clean_title("Never Gonna Give You Up (Official Video) [4K Remaster]"),"Never Gonna Give You Up","title 1");
 eq(lastfm_clean_title("Hello (Official Music Video)"),"Hello","title 2");
 eq(lastfm_clean_title("Song (feat. Someone) [Lyrics]"),"Song (feat. Someone)","title 3");
 eq(lastfm_clean_title("Shadow (Remix)"),"Shadow (Remix)","title 4");
 eq(lastfm_clean_title("Live Forever (Live)"),"Live Forever (Live)","title 5");
 eq(lastfm_clean_title("(Official Video)"),"(Official Video)","title only noise");
 eq(lastfm_clean_artist("Adele - Topic"),"Adele","artist topic");
 eq(lastfm_clean_artist("AdeleVEVO"),"Adele","artist vevo");
 eq(lastfm_clean_artist("Metallica"),"Metallica","artist plain");
 lastfm_init("build/lastfm-test.json");
 std::string j=lastfm_json();printf("%s\n",j.c_str());
 lastfm_track("Metallica","Enter Sandman",331);lastfm_played(48000*200);   // not connected: nothing queued
 j=lastfm_json();if(j.find("\"pending\":0")==std::string::npos){printf("FAIL queued while not connected\n");bad++;}
 if(getenv("LASTFM_API_URL")){   // online against tools' stand-in server (tests/lastfm_mock.py)
  auto wait=[](const char *what,int secs){for(int i=0;i<secs*10;i++){if(lastfm_json().find(what)!=std::string::npos)return true;usleep(100000);}return false;};
  lastfm_login();if(!wait("last.fm/api/auth",5)){printf("FAIL no link\n");bad++;}
  if(!wait("\"connected\":true",20)){printf("FAIL not connected: %s\n",lastfm_json().c_str());bad++;}
  lastfm_track("AdeleVEVO","Hello (Official Video)",295);lastfm_played(48000*100);
  if(lastfm_json().find("\"pending\":0")==std::string::npos){printf("FAIL queued too early\n");bad++;}
  lastfm_played(48000*50);   // 150 s > half of 295
  if(!wait("\"sent\":1",10)){printf("FAIL scrobble not sent: %s\n",lastfm_json().c_str());bad++;}
  lastfm_track("Someone","Intro",20);lastfm_played(48000*20);   // under 30 s: never
  lastfm_track("","",0);lastfm_played(48000*300);
  lastfm_track("Hall and Oates","Out of Touch",0);lastfm_played(48000*239);usleep(300000);
  if(lastfm_json().find("\"sent\":1")==std::string::npos){printf("FAIL extra scrobble\n");bad++;}
  lastfm_played(48000);   // 240 s: an unknown length counts at 4 minutes
  if(!wait("\"sent\":2",10)){printf("FAIL second scrobble: %s\n",lastfm_json().c_str());bad++;}
  printf("%s\n",lastfm_json().c_str());
  lastfm_logout();
 }
 printf(bad?"%d FAILED\n":"all ok\n",bad);return bad!=0;
}
