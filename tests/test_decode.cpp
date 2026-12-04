#include "decode.h"
#include "source.h"
#include <cassert>
#include <cmath>
#include <fstream>
#include <iterator>
#include "yt/types.hpp"
void order_formats(std::vector<yt::Format>&audio,int level);
static std::vector<int> order(int level,std::vector<std::pair<int,long long>> in){std::vector<yt::Format> v;for(auto&p:in){yt::Format f;f.itag=p.first;f.bitrate=p.second;v.push_back(f);}order_formats(v,level);std::vector<int> out;for(auto&f:v)out.push_back(f.itag);return out;}
static void test_quality(){
 const std::vector<std::pair<int,long long>> vos={{139,50442},{140,131168},{249,54964},{250,70201},{251,132953}};
 assert((order(QUALITY_HIGH,vos)==std::vector<int>{251,140,250,249,139}));
 assert((order(QUALITY_NORMAL,vos)==std::vector<int>{250,249,139,140,251}));
 assert((order(QUALITY_LOW,vos)==std::vector<int>{249,139,250,140,251}));
 assert((order(QUALITY_LOW,{{140,131168},{251,132953}})==std::vector<int>{140,251}));   /* nothing under the cap: the smallest first */
 assert((order(QUALITY_HIGH,{{774,275716},{141,259568},{251,132953}})==std::vector<int>{774,141,251}));
 for(int q=QUALITY_AUTO;q<=QUALITY_LOW;q++)assert(quality_from_name(quality_name(q))==q);
 assert(quality_from_name("ultra")==-1);
 source_set_quality(QUALITY_LOW);assert(source_quality()==QUALITY_LOW);source_set_quality(9);assert(source_quality()==QUALITY_LOW);source_set_quality(QUALITY_AUTO);
}
int main(int argc,char**argv){assert(argc==2);test_quality();std::ifstream f(argv[1],std::ios::binary);std::vector<unsigned char>b((std::istreambuf_iterator<char>(f)),{});size_t frames=0;double energy=0;std::string e;bool ok=decode_audio(b,[&](const int16_t*p,size_t n){frames+=n;for(size_t i=0;i<n*2;i++)energy+=std::abs((int)p[i]);return true;},e);assert(ok&&frames>=47900&&frames<=48100&&energy>100000);
 assert(source_id("https://music.youtube.com/playlist?list=PL_abc-123&si=x","list")=="PL_abc-123");assert(source_id("https://evil.test/playlist?list=abc","list").empty());assert(source_id("https://music.youtube.com/watch?v=abcdefghijk","v")=="abcdefghijk");assert(source_id("https://youtu.be/abcdefghijk?x=1","v")=="abcdefghijk");assert(source_id("https://youtube.com.evil.test/playlist?list=abc","list").empty());assert(source_id("bad/../../x","list").empty());
 frames=0;e.clear();assert(!decode_audio(b,[&](const int16_t*,size_t){return false;},e));std::vector<unsigned char>bad{1,2,3};assert(!decode_audio(bad,[&](const int16_t*,size_t){return true;},e));printf("PASS: stereo 48 kHz frames, audio energy, cancellation, invalid audio, URL validation\n");}
