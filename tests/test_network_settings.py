#!/usr/bin/env python3
"""Exercise production JSON/persistence handlers with a temporary host filesystem."""
from pathlib import Path
import json
import subprocess
import tempfile
root=Path(__file__).resolve().parents[1]
s=(root/"src/main.cpp").read_text()
def fn(start):
    begin=s.index(start)
    if start=="static int network_settings(":
        return s[begin:s.index("\n}",begin)+2]
    return s[begin:s.index("\n",begin)]
prefix=r'''
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>
JSON_HEADER
struct Track{std::string id,title,artist;};
static std::mutex mutex_;
static std::vector<Track> queue_;
static std::string url_,pending_,saved_track_,name_;
static size_t index_,saved_index_;
static int volume_=100,mode;
static int console_curl_nanodns(){return mode;}
static void console_curl_set_nanodns(int v){mode=!!v;}
static void radio_station_name(const char*){}
namespace yt::log{static void line(const char*,...){} }
'''.replace("JSON_HEADER","#include "+json.dumps(str(root/"vendor/yt/third_party/yyjson/yyjson.h")))
body="\n".join(fn(n) for n in ["static std::string quote(","static std::string string_get(","static bool save_locked(","static void load_settings(","static int network_settings("])
body=body.replace("/data/vi-ytm/","") # redirect only filenames, not implementation logic
suffix=r'''
static int apply(const char *text){auto*d=yyjson_read(text,strlen(text),0);assert(d);int r=network_settings(yyjson_doc_get_root(d));yyjson_doc_free(d);return r;}
static std::string read(){std::ifstream f("settings.json");return std::string(std::istreambuf_iterator<char>(f),{});}
int main(){
 assert(!mode);load_settings();assert(!mode);
 url_="playlist";name_="station";volume_=75;queue_.push_back({"track","title","artist"});
 assert(apply("{\"nano_dns\":true}")==200);assert(mode==1);auto saved=read();assert(saved.find("\"nano_dns\":true")!=std::string::npos);assert(saved.find("\"volume\":75")!=std::string::npos);
 mode=0;load_settings();assert(mode==1);assert(pending_=="playlist"&&saved_track_=="track"&&name_=="station");
 for(const char *bad:{"{}","{\"nano_dns\":1}","{\"nano_dns\":\"true\"}","{\"nano_dns\":null}"}){assert(apply(bad)==400);assert(mode==1);assert(read()==saved);}
 assert(apply("{\"nano_dns\":false}")==200);assert(!mode);saved=read();mode=1;load_settings();assert(!mode);
 std::filesystem::create_directory("settings.json.tmp");assert(apply("{\"nano_dns\":true}")==500);assert(!mode&&read()==saved);std::filesystem::remove("settings.json.tmp");
 {std::ofstream f("settings.json");f<<"{\"volume\":90,\"name\":\"old profile\"}";}mode=0;load_settings();assert(!mode&&volume_==90&&name_=="old profile");
 puts("network settings: strict boolean, persistence/reload, legacy settings and rollback on IO failure OK");
}
'''
build=root/"build";build.mkdir(exist_ok=True)
generated=build/"test-network-settings.cpp";generated.write_text(prefix+body+suffix)
obj=build/"test-network-yyjson.o";exe=build/"test-network-settings"
subprocess.run(["cc","-O1","-c",str(root/"vendor/yt/third_party/yyjson/yyjson.c"),"-o",str(obj)],check=True)
subprocess.run(["c++","-std=c++20","-Wall","-Wextra","-Werror",str(generated),str(obj),"-o",str(exe)],check=True)
with tempfile.TemporaryDirectory(prefix="network-settings-",dir=build) as temp:
    subprocess.run([str(exe)],cwd=temp,check=True)
