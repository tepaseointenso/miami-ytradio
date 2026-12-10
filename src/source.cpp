#include "source.h"
#include "lang.h"
#include "account.h"
#include "yt/innertube.hpp"
#include "yt/decipher.hpp"
#include "yt/log.hpp"
#include <curl/curl.h>
#ifndef VI_YTM_HOST
#include "console_curl.h"
#endif
#include <set>
#include <algorithm>
#include <cctype>
#include <cstring>
std::string source_id(const std::string &v,const std::string &key){
 std::string s=v;if(v.find("://")!=std::string::npos){auto start=v.find("://")+3;auto end=v.find('/',start);std::string host=v.substr(start,end-start);if(host!="music.youtube.com"&&host!="www.youtube.com"&&host!="youtube.com"&&host!="youtu.be")return {};
  auto q=v.find(key+"=");if(q!=std::string::npos){q+=key.size()+1;s=v.substr(q,v.find_first_of("&#",q)-q);}else if(key=="v"&&host=="youtu.be"&&end!=std::string::npos)s=v.substr(end+1,v.find_first_of("?#",end+1)-end-1);else return {};
 }
 if(s.empty()||s.size()>160)return {};for(unsigned char c:s)if(!isalnum(c)&&c!='_'&&c!='-')return {};return s;
}
static std::string artist_name(std::string a){static const char *const tails[]={" - Topic","VEVO"};for(const char*t:tails){size_t n=strlen(t);if(a.size()>n&&a.compare(a.size()-n,n,t)==0)a.erase(a.size()-n);}while(!a.empty()&&a.back()==' ')a.pop_back();return a;}
bool source_playlist(const std::string &v,std::string &name,std::string &error,const std::function<bool(const std::vector<Track>&)> &page){
 name.clear();std::string id=source_id(v,"list");
 if(id.empty()){id=source_id(v,"v");if(id.size()==11){page({{id,id,{}}});return true;}error=L("Enlace de playlist o cancion de YouTube no valido","Not a valid YouTube playlist or song link");return false;}
 std::string token=account_token();
 if(!token.empty()){std::string e;if(account_playlist(token,id,name,e,page))return true;yt::log::line("playlist %s through the account failed (%s): anonymous",id.c_str(),e.c_str());}
 name=public_playlist_name(id);
 yt::InnerTube y;y.set_timeout(8);std::vector<Track> tracks;std::set<std::string> seen;
 yt::FeedPage fp;std::string token2;std::set<std::string> tokens;
 for(int i=0;i<20;i++){if(!y.playlist(id,&fp,token2)){if(tracks.empty()){error=fp.error.empty()?"YouTube no entrego la playlist":fp.error;return false;}break;}
  size_t before=tracks.size();
  for(auto &item:fp.items)if(item.video_id.size()==11&&seen.insert(item.video_id).second)tracks.push_back({item.video_id,item.title,artist_name(item.author)});
  if(tracks.size()>before&&!page(tracks))return true;
  token2=fp.continuation;if(token2.empty()||!tokens.insert(token2).second||tracks.size()>=1000)break;
 }
 if(tracks.empty()){error=L("La playlist esta vacia, es privada o YouTube no la entrego","The playlist is empty, private, or YouTube did not return it");return false;}return true;
}
std::vector<Found> source_search(const std::string &q,std::string &error){
 std::vector<Found> out;std::string token=account_token();
 for(int pass=token.empty()?1:0;pass<2&&out.empty();pass++){
  yt::InnerTube y;y.set_timeout(8);if(pass==0)y.set_access_token(token);yt::FeedPage fp;
  if(!y.search(q,&fp)){error=fp.error.empty()?L("YouTube no respondio a la busqueda","YouTube did not answer the search"):fp.error;continue;}
  std::set<std::string> seen;
  for(auto &it:fp.items){if(it.video_id.size()!=11||it.live||it.length_s>1200||!seen.insert(it.video_id).second)continue;
   out.push_back({it.video_id,it.title,artist_name(it.author),it.thumbnail_url});if(out.size()>=20)break;}
 }
 if(!out.empty())error.clear();else if(error.empty())error=L("Sin resultados","No results");
 yt::log::line("search \"%s\": %zu songs",q.c_str(),out.size());return out;
}
struct Transfer{Song *song;const std::atomic<unsigned>*generation;unsigned expected;};
static size_t collect(char *p,size_t a,size_t b,void *opaque){auto&t=*(Transfer*)opaque;size_t n=a*b;if(t.generation->load()!=t.expected||n>160u*1024*1024-t.song->bytes.size())return 0;t.song->bytes.insert(t.song->bytes.end(),p,p+n);return n;}
static int progress(void *opaque,curl_off_t,curl_off_t,curl_off_t,curl_off_t){auto&t=*(Transfer*)opaque;return t.generation->load()!=t.expected;}
/* One song's audio, whole, in memory (decode.cpp plays it from there).
   vi-ytm 1.0.6:
   - pass 0 asks only the client that answered last time (it used to ask all five on every song, four refused);
   - a 403 on a format ends that answer (its other formats got 403 too, radio.log of issue #13): the next pass asks
     YouTube again for fresh links, from every client;
   - songs that need the age check get a last pass through the signed-in account;
   - long videos (full radio station recordings, an hour or more) fit: the best format up to 48 MB, else the smallest up
     to 160 MB (6 h at the lowest bitrate). */
static const size_t kSongMax=160u*1024*1024,kSongGood=48u*1024*1024;
static bool fetch_format(Song &song,const std::string &url,const yt::Format &f,const yt::VideoInfo &v,const Track &track,
                         const std::atomic<unsigned> &generation,unsigned expected,long &status,std::string &error){
 song.bytes.clear();
 CURLcode rc=CURLE_OK;status=0;bool complete=false;
 const size_t chunk=1024*1024;
 if(f.content_length>0)song.bytes.reserve((size_t)f.content_length);
 while(song.bytes.size()<kSongMax){
  size_t before=song.bytes.size();
  if(f.content_length>0&&before>=(size_t)f.content_length){complete=true;break;}
  size_t last=before+chunk-1;if(f.content_length>0&&last>=(size_t)f.content_length)last=(size_t)f.content_length-1;
  std::string range=std::to_string(before)+"-"+std::to_string(last);
  CURL*c=curl_easy_init();if(!c){error="curl init";return false;}
#ifndef VI_YTM_HOST
  console_curl_setup(c);
#endif
  Transfer t{&song,&generation,expected};curl_easy_setopt(c,CURLOPT_URL,url.c_str());curl_easy_setopt(c,CURLOPT_RANGE,range.c_str());curl_easy_setopt(c,CURLOPT_NOSIGNAL,1L);curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,1L);curl_easy_setopt(c,CURLOPT_MAXREDIRS,3L);curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,8L);curl_easy_setopt(c,CURLOPT_TIMEOUT,30L);curl_easy_setopt(c,CURLOPT_LOW_SPEED_LIMIT,1024L);curl_easy_setopt(c,CURLOPT_LOW_SPEED_TIME,10L);curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,collect);curl_easy_setopt(c,CURLOPT_WRITEDATA,&t);curl_easy_setopt(c,CURLOPT_NOPROGRESS,0L);curl_easy_setopt(c,CURLOPT_XFERINFOFUNCTION,progress);curl_easy_setopt(c,CURLOPT_XFERINFODATA,&t);
  rc=curl_easy_perform(c);curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status);curl_easy_cleanup(c);
  if(rc!=CURLE_OK||status<200||status>=300)break;
  if(status==200){complete=before==0;break;}
  if(song.bytes.size()==before)break;
  if(f.content_length<=0&&song.bytes.size()-before<chunk){complete=true;break;}
 }
 yt::log::line("audio id=%s client=%s itag=%d http=%ld bytes=%zu complete=%d result=%d",track.id.c_str(),v.client.c_str(),f.itag,status,song.bytes.size(),complete,(int)rc);
 if(complete&&rc==CURLE_OK&&!song.bytes.empty())return true;
 error="YouTube audio HTTP "+std::to_string(status)+" / "+curl_easy_strerror(rc);return false;
}
static std::vector<yt::Format> pick_formats(const yt::VideoInfo &v){
 std::vector<yt::Format> audio;
 for(auto&f:v.formats)if(yt::is_audio_codec(f.codec)&&f.content_length<=(long long)kSongMax)audio.push_back(f);
 std::sort(audio.begin(),audio.end(),[](const auto&a,const auto&b){
  bool ag=a.content_length<=(long long)kSongGood,bg=b.content_length<=(long long)kSongGood;
  if(ag!=bg)return ag;                                       /* the ones that fit in 48 MB first, best bitrate first */
  return ag?a.bitrate>b.bitrate:a.content_length<b.content_length;});   /* then the smallest of the big ones */
 return audio;
}
Song source_song(const Track &track,const std::atomic<unsigned> &generation,unsigned expected){
 Song song;song.track=track;std::string error;
 for(int pass=0;pass<3;pass++){
  if(generation.load()!=expected)return song;
  yt::InnerTube y;y.set_timeout(8);std::vector<yt::VideoInfo> variants;std::string perr;
  if(pass==0)y.set_first_answer(true);
  if(pass==2){std::string token=account_token();bool age=error.find("age")!=std::string::npos||error.find("edad")!=std::string::npos||error.find("Sign in")!=std::string::npos;
   if(token.empty()||!age)break;y.set_access_token(token);yt::log::line("song %s: trying through the account (%s)",track.id.c_str(),error.c_str());}
  if(!y.player_variants(track.id,&variants,&perr)){error=perr;if(pass==0)continue;if(pass==1)continue;break;}
  for(auto&v:variants){if(generation.load()!=expected)return song;
   yt::Descrambler decipher;
   for(auto&f:pick_formats(v)){if(generation.load()!=expected)return song;std::string url=f.url;
    if(f.ciphered){if(!decipher.ready()&&!decipher.prepare(v.player_js_url,&error))continue;url=decipher.descramble(f.cipher_url,f.cipher_s,f.cipher_sp,&error);if(url.empty())continue;}
    long status=0;
    if(fetch_format(song,url,f,v,track,generation,expected,status,error)){if(!v.title.empty())song.track.title=v.title;if(song.track.artist.empty())song.track.artist=artist_name(v.author);song.length_s=v.length_s;return song;}
    if(status==403)break;                                    /* this answer's links are refused: the next answer / pass */
   }
  }
 }
 song.bytes.clear();song.bytes.shrink_to_fit();song.error=error.empty()?"YouTube no ofrecio audio reproducible":error;return song;
}
std::vector<Track> source_related(const std::string &id,bool long_form){
 std::vector<Track> out;yt::InnerTube y;y.set_timeout(8);yt::FeedPage fp;
 if(!y.related(id,&fp)){yt::log::line("related %s: %s",id.c_str(),fp.error.c_str());return out;}
 std::set<std::string> seen{id};
 for(auto&it:fp.items){if(it.video_id.size()!=11||it.live||it.length_s>6*3600||!seen.insert(it.video_id).second)continue;
  if(long_form?it.length_s<20*60:(it.length_s<60||it.length_s>12*60))continue;
  if(long_form){std::string lt=it.title;for(auto&ch:lt)ch=(char)tolower((unsigned char)ch);   /* other stations, not long video essays */
   if(lt.find("radio")==std::string::npos&&lt.find(" fm")==std::string::npos)continue;}
  out.push_back({it.video_id,it.title,artist_name(it.author)});if(out.size()>=25)break;}
 yt::log::line("related %s: %zu songs",id.c_str(),out.size());return out;
}
bool source_like(const std::string &id,std::string &error){
 std::string token=account_token();if(token.empty()){error=L("Conecta tu cuenta de YouTube para usar Me gusta","Connect your YouTube account to use Like");return false;}
 yt::InnerTube y;y.set_timeout(8);y.set_access_token(token);std::string why;if(y.like(id,&why))return true;
 yt::log::line("like %s refused: %s",id.c_str(),why.c_str());error=L("YouTube no lo aceptó (si sigue pasando, vuelve a conectar tu cuenta)","YouTube refused it (if it keeps happening, connect your account again)");return false;
}
