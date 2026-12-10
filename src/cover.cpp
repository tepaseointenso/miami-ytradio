#include "cover.h"
#include <turbojpeg.h>
#include <curl/curl.h>
#ifndef VI_YTM_HOST
#include "console_curl.h"
#endif
#include <algorithm>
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
