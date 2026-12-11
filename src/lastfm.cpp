// vi-ytm 2.1: Last.fm scrobbling (lastfm.h). Last.fm API 2.0: every call is a POST to ws.audioscrobbler.com/2.0/ signed
// with api_sig = md5(the parameters sorted by name, each as name+value, then the secret). Sign-in is the desktop flow:
// auth.getToken, the user allows that token at last.fm/api/auth, auth.getSession turns it into a session key that does not
// expire (kept in the file with the queue). Network calls run on worker threads, never under the lock.
#include "lastfm.h"
#include "lang.h"
#include "yt/http.hpp"
#include "yt/log.hpp"
#include "third_party/yyjson/yyjson.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <mutex>
#include <thread>
#include <unistd.h>
#include <vector>

#ifndef LASTFM_API_KEY
#define LASTFM_API_KEY ""
#endif
#ifndef LASTFM_API_SECRET
#define LASTFM_API_SECRET ""
#endif

namespace {
constexpr const char *kApi="https://ws.audioscrobbler.com/2.0/";
const std::string kKey=LASTFM_API_KEY,kSecret=LASTFM_API_SECRET;
bool available(){return !kKey.empty()&&!kSecret.empty();}

struct Scrobble{std::string artist,title;long long ts=0;unsigned len=0;};
enum State{off,asking,open_link,connected,expired,failed,session_lost,unavailable};

std::mutex m;std::condition_variable cv;
std::string file,sk,user,url,error;State st=off;unsigned flow=0,qgen=0;long long sent=0;
std::vector<Scrobble> queue;                 // oldest first, at most kMaxQueue
constexpr size_t kMaxQueue=2000,kBatch=50;   // Last.fm takes up to 50 scrobbles per call
Scrobble np;bool np_due=false;               // "Now playing" waiting to be sent
Scrobble cur;bool cur_on=false;unsigned long long cur_frames=0,cur_need=0;   // the song playing, until it is scrobbled
long long retry_at=0;int backoff_s=0;         // after a failed send (steady seconds)
bool worker_on=false;

long long now_s(){return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
std::string esc(const std::string &s){std::string o;for(unsigned char c:s){if(c=='"'||c=='\\'){o+='\\';o+=(char)c;}else if(c<32){char b[8];snprintf(b,sizeof b,"\\u%04x",c);o+=b;}else o+=(char)c;}return o;}
std::string form(const std::string &s){std::string o;char b[4];for(unsigned char c:s){if(isalnum(c)||c=='-'||c=='_'||c=='.'||c=='~')o+=(char)c;else{snprintf(b,sizeof b,"%%%02X",c);o+=b;}}return o;}
std::string str(yyjson_val *v){const char *s=yyjson_get_str(v);return s?s:"";}

void save_locked(){
 if(file.empty())return;
 std::string s="{\"key\":\""+esc(sk)+"\",\"user\":\""+esc(user)+"\",\"sent\":"+std::to_string(sent)+",\"queue\":[";
 for(size_t i=0;i<queue.size();i++){if(i)s+=',';s+="{\"a\":\""+esc(queue[i].artist)+"\",\"t\":\""+esc(queue[i].title)+"\",\"ts\":"+std::to_string(queue[i].ts)+",\"d\":"+std::to_string(queue[i].len)+"}";}
 s+="]}";std::string tmp=file+".tmp";FILE *f=fopen(tmp.c_str(),"w");if(!f)return;
 bool ok=fwrite(s.data(),1,s.size(),f)==s.size();if(fflush(f)||fsync(fileno(f)))ok=false;if(fclose(f))ok=false;
 if(ok)rename(tmp.c_str(),file.c_str());else remove(tmp.c_str());
}
void load_locked(){
 FILE *f=fopen(file.c_str(),"rb");if(!f)return;std::string b;char buf[8192];size_t n;while((n=fread(buf,1,sizeof buf,f))>0)b.append(buf,n);fclose(f);
 yyjson_doc *d=yyjson_read(b.data(),b.size(),0);if(!d)return;yyjson_val *r=yyjson_doc_get_root(d);
 sk=str(yyjson_obj_get(r,"key"));user=str(yyjson_obj_get(r,"user"));sent=yyjson_get_sint(yyjson_obj_get(r,"sent"));
 size_t i,max;yyjson_val *x;yyjson_arr_foreach(yyjson_obj_get(r,"queue"),i,max,x){Scrobble s{str(yyjson_obj_get(x,"a")),str(yyjson_obj_get(x,"t")),yyjson_get_sint(yyjson_obj_get(x,"ts")),(unsigned)yyjson_get_uint(yyjson_obj_get(x,"d"))};
  if(!s.artist.empty()&&!s.title.empty()&&queue.size()<kMaxQueue)queue.push_back(s);}
 yyjson_doc_free(d);
}

// One signed call. Returns false when the request never got an answer (network); otherwise true with err = Last.fm's
// error code (0 = none), msg its message and doc the parsed answer (the caller frees it).
bool call(std::map<std::string,std::string> p,int &err,std::string &msg,yyjson_doc *&doc){
 err=0;msg.clear();doc=nullptr;p["api_key"]=kKey;
 std::string sig,body;for(auto &kv:p){sig+=kv.first+kv.second;body+=(body.empty()?"":"&")+kv.first+"="+form(kv.second);}
 body+="&api_sig="+lastfm_md5_hex(sig+kSecret)+"&format=json";
 yt::http::Request rq;rq.method="POST";rq.url=kApi;
#ifdef VI_YTM_HOST
 if(const char *u=getenv("LASTFM_API_URL"))rq.url=u;   // tests/test_lastfm.cpp: a local stand-in for Last.fm
#endif
rq.body=body;rq.timeout_s=20;rq.max_bytes=1u<<20;
 rq.headers={{"Content-Type","application/x-www-form-urlencoded"},{"User-Agent","MiamiYTRadio/2.1"}};
 auto r=yt::http::perform(rq);if(!r.ok()||r.status==0){msg=r.error;return false;}
 doc=yyjson_read(r.body.data(),r.body.size(),0);yyjson_val *root=doc?yyjson_doc_get_root(doc):nullptr;
 yyjson_val *e=yyjson_obj_get(root,"error");
 if(e){err=(int)yyjson_get_int(e);msg=str(yyjson_obj_get(root,"message"));}
 else if(r.status>=500){err=16;msg="HTTP "+std::to_string(r.status);}   // Last.fm down: "temporarily unavailable", retried
 else if(!root||r.status>=400){err=-1;msg="HTTP "+std::to_string(r.status);}
 return true;
}
bool retry_later(int err){return err==8||err==11||err==16||err==29;}   // operation failed / offline / unavailable / rate limit

void lose_session_locked(){sk.clear();user.clear();queue.clear();qgen++;np_due=false;st=session_lost;save_locked();yt::log::line("lastfm: the session is no longer valid");}

void worker(){
 for(;;){
  std::unique_lock<std::mutex> l(m);
  cv.wait_for(l,std::chrono::seconds(30),[]{return np_due||(!queue.empty()&&!sk.empty()&&now_s()>=retry_at);});
  if(sk.empty()){np_due=false;continue;}
  if(np_due){Scrobble n=np;np_due=false;unsigned g=qgen;std::string key=sk;l.unlock();
   std::map<std::string,std::string> p{{"method","track.updateNowPlaying"},{"artist",n.artist},{"track",n.title},{"sk",key}};if(n.len)p["duration"]=std::to_string(n.len);
   int err;std::string msg;yyjson_doc *d;bool ok=call(p,err,msg,d);if(d)yyjson_doc_free(d);
   l.lock();if(ok&&err==9&&g==qgen)lose_session_locked();
   if(!ok||err)yt::log::line("lastfm: now playing not sent (%d %s)",err,msg.c_str());}
  if(queue.empty()||sk.empty()||now_s()<retry_at)continue;
  std::vector<Scrobble> batch(queue.begin(),queue.begin()+std::min(queue.size(),kBatch));unsigned g=qgen;std::string key=sk;l.unlock();
  std::map<std::string,std::string> p{{"method","track.scrobble"},{"sk",key}};
  for(size_t i=0;i<batch.size();i++){std::string n="["+std::to_string(i)+"]";p["artist"+n]=batch[i].artist;p["track"+n]=batch[i].title;p["timestamp"+n]=std::to_string(batch[i].ts);if(batch[i].len)p["duration"+n]=std::to_string(batch[i].len);}
  int err;std::string msg;yyjson_doc *d;bool ok=call(p,err,msg,d);
  int accepted=-1,ignored=0;if(ok&&!err&&d){yyjson_val *a=yyjson_obj_get(yyjson_obj_get(yyjson_obj_get(yyjson_doc_get_root(d),"scrobbles"),"@attr"),"accepted");yyjson_val *ig=yyjson_obj_get(yyjson_obj_get(yyjson_obj_get(yyjson_doc_get_root(d),"scrobbles"),"@attr"),"ignored");
   accepted=yyjson_is_int(a)?(int)yyjson_get_int(a):atoi(str(a).c_str());ignored=yyjson_is_int(ig)?(int)yyjson_get_int(ig):atoi(str(ig).c_str());}
  if(d)yyjson_doc_free(d);
  l.lock();if(g!=qgen)continue;   // signed out meanwhile: that queue is gone
  if(ok&&!err){queue.erase(queue.begin(),queue.begin()+std::min(queue.size(),batch.size()));sent+=accepted>0?accepted:0;retry_at=0;backoff_s=0;save_locked();
   yt::log::line("lastfm: %zu scrobbles sent (%d accepted, %d ignored), %zu waiting",batch.size(),accepted,ignored,queue.size());}
  else if(ok&&err==9)lose_session_locked();
  else if(!ok||retry_later(err)){backoff_s=backoff_s?std::min(backoff_s*2,900):60;retry_at=now_s()+backoff_s;yt::log::line("lastfm: scrobbles not sent (%d %s), again in %d s",err,msg.c_str(),backoff_s);}
  else{queue.erase(queue.begin(),queue.begin()+std::min(queue.size(),batch.size()));save_locked();yt::log::line("lastfm: %zu scrobbles refused (%d %s), dropped",batch.size(),err,msg.c_str());}
 }
}
const char *state_text(){
 switch(st){
  case asking:return L("Pidiendo un enlace a Last.fm","Asking Last.fm for a link");
  case open_link:return L("Abre el enlace y pulsa «Sí, permitir acceso». Esta página se actualiza sola.","Open the link and press “Yes, allow access”. This page updates by itself.");
  case connected:return L("Conectado","Connected");
  case expired:return L("El enlace caducó: pide otro","The link expired: ask for a new one");
  case failed:return L("No se pudo conectar con Last.fm","Could not connect to Last.fm");
  case session_lost:return L("Last.fm cerró la sesión: conecta otra vez","Last.fm ended the session: connect again");
  case unavailable:return L("Last.fm no está disponible en esta versión","Last.fm is not available in this build");
  default:return L("Sin conectar","Not connected");
 }
}
bool word_tag(const std::string &inside){   // a bracket of YouTube noise: (Official Video), [Lyrics], (HD), (Audio)...
 std::string w,s;for(char c:inside)s+=(char)tolower((unsigned char)c);if(s.find("official")!=std::string::npos)return true;
 static const char *tags[]={"video","lyric","lyrics","audio","visualizer","visualiser","hd","hq","4k","mv","m/v","clip","videoclip"};
 s+=' ';for(char c:s){if(isalnum((unsigned char)c)||c=='/')w+=c;else{for(auto *t:tags)if(w==t)return true;w.clear();}}
 return false;
}
std::string trim(std::string s){while(!s.empty()&&isspace((unsigned char)s.back()))s.pop_back();size_t i=0;while(i<s.size()&&isspace((unsigned char)s[i]))i++;return s.substr(i);}
} // namespace

std::string lastfm_md5_hex(const std::string &data){
 static const uint32_t K[64]={
  0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
  0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
  0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
  0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391};
 static const unsigned R[64]={7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22,5,9,14,20,5,9,14,20,5,9,14,20,5,9,14,20,
  4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23,6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21};
 uint32_t h[4]={0x67452301,0xefcdab89,0x98badcfe,0x10325476};
 std::string msg=data;uint64_t bits=(uint64_t)data.size()*8;msg+=(char)0x80;while(msg.size()%64!=56)msg+=(char)0;for(int i=0;i<8;i++)msg+=(char)((bits>>(8*i))&0xff);
 for(size_t off=0;off<msg.size();off+=64){
  uint32_t w[16];for(int i=0;i<16;i++){const unsigned char *p=(const unsigned char*)msg.data()+off+i*4;w[i]=p[0]|(p[1]<<8)|(p[2]<<16)|((uint32_t)p[3]<<24);}
  uint32_t a=h[0],b=h[1],c=h[2],d=h[3];
  for(unsigned i=0;i<64;i++){uint32_t f,g;
   if(i<16){f=(b&c)|(~b&d);g=i;}else if(i<32){f=(d&b)|(~d&c);g=(5*i+1)%16;}else if(i<48){f=b^c^d;g=(3*i+5)%16;}else{f=c^(b|~d);g=(7*i)%16;}
   uint32_t t=d,x=a+f+K[i]+w[g];d=c;c=b;b=b+((x<<R[i])|(x>>(32-R[i])));a=t;}
  h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;
 }
 std::string o;char buf[3];for(uint32_t v:h)for(int i=0;i<4;i++){snprintf(buf,sizeof buf,"%02x",(v>>(8*i))&0xff);o+=buf;}
 return o;
}
// "Song (Official Video) [HD]" -> "Song"; brackets that are part of the name ("(feat. X)", "(Remix)", "(Live)") stay
std::string lastfm_clean_title(const std::string &title){
 std::string o;size_t i=0;
 while(i<title.size()){char c=title[i];char close=c=='('?')':c=='['?']':0;
  if(close){size_t e=title.find(close,i+1);if(e!=std::string::npos&&word_tag(title.substr(i+1,e-i-1))){i=e+1;continue;}}
  o+=c;i++;}
 o=trim(o);std::string out;for(char c:o)if(!(c==' '&&!out.empty()&&out.back()==' '))out+=c;   // no double spaces left behind
 return out.empty()?trim(title):out;
}
// "Adele - Topic" -> "Adele", "AdeleVEVO" -> "Adele"
std::string lastfm_clean_artist(const std::string &artist){
 std::string a=trim(artist);
 if(a.size()>8&&a.compare(a.size()-8,8," - Topic")==0)a.resize(a.size()-8);
 if(a.size()>4&&a.compare(a.size()-4,4,"VEVO")==0)a=trim(a.substr(0,a.size()-4));
 return a;
}

void lastfm_init(const std::string &path){
 std::lock_guard<std::mutex> l(m);file=path;load_locked();
 st=!available()?unavailable:sk.empty()?off:connected;
 if(!sk.empty())yt::log::line("lastfm: connected as %s, %zu scrobbles waiting",user.c_str(),queue.size());
 if(!worker_on){worker_on=true;std::thread(worker).detach();}
}
std::string lastfm_json(){
 std::lock_guard<std::mutex> l(m);
 return "{\"available\":"+std::string(available()?"true":"false")+",\"connected\":"+(sk.empty()?"false":"true")+",\"user\":\""+esc(user)+"\",\"state\":\""+esc(state_text())+
        "\",\"url\":\""+esc(url)+"\",\"error\":\""+esc(error)+"\",\"sent\":"+std::to_string(sent)+",\"pending\":"+std::to_string(queue.size())+"}";
}
void lastfm_login(){
 unsigned mine;{std::lock_guard<std::mutex> l(m);if(!available()){st=unavailable;return;}mine=++flow;url.clear();error.clear();st=asking;}
 std::thread([mine]{
  int err;std::string msg;yyjson_doc *d;bool ok=call({{"method","auth.getToken"}},err,msg,d);
  std::string token=ok&&!err&&d?str(yyjson_obj_get(yyjson_doc_get_root(d),"token")):std::string();if(d)yyjson_doc_free(d);
  {std::lock_guard<std::mutex> l(m);if(flow!=mine)return;
   if(token.empty()){st=failed;error=msg.empty()?"no token":msg;yt::log::line("lastfm: no token (%d %s)",err,msg.c_str());return;}
   url="https://www.last.fm/api/auth/?api_key="+kKey+"&token="+token;st=open_link;}
  for(int i=0;i<120;i++){   // 10 minutes
   std::this_thread::sleep_for(std::chrono::seconds(5));
   {std::lock_guard<std::mutex> l(m);if(flow!=mine)return;}
   ok=call({{"method","auth.getSession"},{"token",token}},err,msg,d);
   std::string key,name;if(ok&&!err&&d){yyjson_val *s=yyjson_obj_get(yyjson_doc_get_root(d),"session");key=str(yyjson_obj_get(s,"key"));name=str(yyjson_obj_get(s,"name"));}if(d)yyjson_doc_free(d);
   std::lock_guard<std::mutex> l(m);if(flow!=mine)return;
   if(!key.empty()){sk=key;user=name;url.clear();st=connected;queue.clear();qgen++;save_locked();cv.notify_all();yt::log::line("lastfm: connected as %s",user.c_str());return;}
   if(!ok||err==14||retry_later(err))continue;   // 14: not allowed yet
   url.clear();if(err==15){st=expired;return;}
   st=failed;error=msg;yt::log::line("lastfm: sign-in failed (%d %s)",err,msg.c_str());return;
  }
  std::lock_guard<std::mutex> l(m);if(flow==mine){url.clear();st=expired;}
 }).detach();
}
void lastfm_logout(){
 std::lock_guard<std::mutex> l(m);flow++;sk.clear();user.clear();url.clear();error.clear();queue.clear();qgen++;np_due=false;sent=0;st=available()?off:unavailable;save_locked();
 yt::log::line("lastfm: signed out on the console");
}
void lastfm_track(const std::string &artist,const std::string &title,unsigned length_s){
 std::lock_guard<std::mutex> l(m);cur_on=false;
 std::string a=lastfm_clean_artist(artist),t=lastfm_clean_title(title);
 if(sk.empty()||a.empty()||t.empty())return;
 Scrobble s{a,t,(long long)time(nullptr),length_s};
 np=s;np_due=true;cv.notify_all();
 if(length_s&&length_s<30)return;   // Last.fm: shorter songs are not scrobbled
 cur=s;cur_on=true;cur_frames=0;cur_need=(unsigned long long)(length_s?std::min(length_s/2,240u):240u)*48000;
}
void lastfm_played(unsigned frames){
 std::lock_guard<std::mutex> l(m);if(!cur_on)return;
 cur_frames+=frames;if(cur_frames<cur_need)return;
 cur_on=false;if(sk.empty())return;
 if(queue.size()>=kMaxQueue)queue.erase(queue.begin());
 queue.push_back(cur);save_locked();cv.notify_all();
 yt::log::line("lastfm: scrobble queued (%zu waiting)",queue.size());
}
