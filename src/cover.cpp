#include "cover.h"
#include <turbojpeg.h>
#include <curl/curl.h>
#ifndef VI_YTM_HOST
#include "console_curl.h"
#endif
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <array>
bool cover_from_jpeg(const unsigned char *jpeg,size_t n,std::vector<unsigned char> &rgba){
 tjhandle h=tjInitDecompress();if(!h)return false;int w=0,ht=0,sub=0,cs=0;bool ok=false;
 if(!tjDecompressHeader3(h,jpeg,(unsigned long)n,&w,&ht,&sub,&cs)&&w>0&&ht>0&&w<=4096&&ht<=4096){
  std::vector<unsigned char> px((size_t)w*ht*4);
  if(!tjDecompress2(h,jpeg,(unsigned long)n,px.data(),w,0,ht,TJPF_RGBA,TJFLAG_FASTDCT)){
   /* YouTube's 4:3 covers (hqdefault) have black bars above and below a 16:9 picture: skip rows that are all dark */
   int top=0,bot=ht;auto dark=[&](int y){long s=0;for(int x=0;x<w;x+=4){const unsigned char*p=&px[((size_t)y*w+x)*4];s+=p[0]+p[1]+p[2];}return s<(long)(w/4)*3*24;};
   while(top<ht/4&&dark(top))top++;while(bot>ht*3/4&&dark(bot-1))bot--;
   int ch=bot-top,side=std::min(w,ch),x0=(w-side)/2,y0=top+(ch-side)/2;
   rgba.assign(128*128*4,0);
   for(int y=0;y<128;y++)for(int x=0;x<128;x++){   /* box filter over the source area of each output pixel */
    int sx0=x0+x*side/128,sx1=std::max(sx0+1,x0+(x+1)*side/128),sy0=y0+y*side/128,sy1=std::max(sy0+1,y0+(y+1)*side/128);
    unsigned r=0,g=0,b=0,c=0;for(int yy=sy0;yy<sy1;yy++)for(int xx=sx0;xx<sx1;xx++){const unsigned char*p=&px[((size_t)yy*w+xx)*4];r+=p[0];g+=p[1];b+=p[2];c++;}
    unsigned char*o=&rgba[((size_t)y*128+x)*4];o[0]=(unsigned char)(r/c);o[1]=(unsigned char)(g/c);o[2]=(unsigned char)(b/c);o[3]=255;}
   ok=true;}
 }
 tjDestroy(h);return ok;
}
static size_t into(char *p,size_t a,size_t b,void *o){auto&v=*(std::vector<unsigned char>*)o;size_t n=a*b;if(v.size()+n>4u*1024*1024)return 0;v.insert(v.end(),p,p+n);return n;}
bool cover_from_url(const std::string &url,std::vector<unsigned char> &rgba){
 std::vector<unsigned char> body;CURL*c=curl_easy_init();if(!c)return false;
#ifndef VI_YTM_HOST
 console_curl_setup(c);
#endif
 curl_easy_setopt(c,CURLOPT_URL,url.c_str());curl_easy_setopt(c,CURLOPT_NOSIGNAL,1L);curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,1L);curl_easy_setopt(c,CURLOPT_MAXREDIRS,3L);curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,8L);curl_easy_setopt(c,CURLOPT_TIMEOUT,20L);curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,into);curl_easy_setopt(c,CURLOPT_WRITEDATA,&body);
 CURLcode rc=curl_easy_perform(c);long status=0;curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status);curl_easy_cleanup(c);
 return rc==CURLE_OK&&status==200&&cover_from_jpeg(body.data(),body.size(),rgba);
}

namespace {
using Sig=std::array<unsigned char,16*16*3>;
Sig signature(const std::vector<unsigned char> &rgba){   // 128x128 RGBA -> 16x16 RGB, each the mean of an 8x8 block
 Sig s{};for(int by=0;by<16;by++)for(int bx=0;bx<16;bx++){unsigned c[3]={0,0,0};
  for(int y=0;y<8;y++)for(int x=0;x<8;x++){const unsigned char *p=&rgba[((size_t)(by*8+y)*128+bx*8+x)*4];c[0]+=p[0];c[1]+=p[1];c[2]+=p[2];}
  for(int k=0;k<3;k++)s[(by*16+bx)*3+k]=(unsigned char)(c[k]/64);}
 return s;
}
int distance10(const Sig &a,const Sig &b){long d=0;for(size_t i=0;i<a.size();i++)d+=std::abs((int)a[i]-(int)b[i]);return (int)(d*10/(long)a.size());}
std::mutex km;std::deque<std::pair<std::string,Sig>> seen;   // newest last, at most 1024
}
int cover_distance(const std::vector<unsigned char> &a,const std::vector<unsigned char> &b){
 if(a.size()!=128*128*4||b.size()!=128*128*4)return 9999;return distance10(signature(a),signature(b));}
std::string cover_key(const std::vector<unsigned char> &rgba){
 if(rgba.size()!=128*128*4)return {};
 Sig s=signature(rgba);std::lock_guard<std::mutex> l(km);
 for(auto it=seen.rbegin();it!=seen.rend();++it)if(distance10(it->second,s)<80)return it->first;
 unsigned long long h=1469598103934665603ull;for(unsigned char c:s){h^=c;h*=1099511628211ull;}
 char k[32];snprintf(k,sizeof k,"img:%016llx",h);seen.emplace_back(k,s);if(seen.size()>1024)seen.pop_front();
 return k;
}
