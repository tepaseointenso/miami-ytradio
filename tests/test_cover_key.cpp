// vi-ytm 2.1: covers of the same album get one key, different covers different keys (real YouTube thumbnails)
#include "cover.h"
#include <cstdio>
#include <fstream>
#include <iterator>
int main(int argc,char**argv){
 std::vector<std::vector<unsigned char>> px;
 for(int i=1;i<argc;i++){std::ifstream f(argv[i],std::ios::binary);std::vector<unsigned char> j((std::istreambuf_iterator<char>(f)),{});std::vector<unsigned char> r;
  if(!cover_from_jpeg(j.data(),j.size(),r)){printf("not a jpeg %s\n",argv[i]);return 1;}px.push_back(r);printf("%-20s %s\n",argv[i],cover_key(r).c_str());}
 printf("\ndistances x10:\n");for(size_t a=0;a<px.size();a++){for(size_t b=0;b<px.size();b++)printf("%5d",cover_distance(px[a],px[b]));printf("\n");}
}
