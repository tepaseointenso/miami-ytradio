#!/usr/bin/env python3
"""Compile the actual atomic resolver selector with host-only lookup stubs."""
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[1]
s=(root/"src/console_curl.c").read_text()
def fn(start):
    i=s.index(start)
    return s[i:s.index("\n}",i)+2]
code=r'''
#include <arpa/inet.h>
#include <assert.h>
#include <stdio.h>
static int console_curl_use_nanodns,system_calls,nano_calls;
static int console_curl_lookup_system(const char *n,struct in_addr *a){(void)n;(void)a;system_calls++;return 11;}
static int console_curl_lookup_nanodns(const char *n,struct in_addr *a){(void)n;(void)a;nano_calls++;return 22;}
'''+"\n".join(fn(n) for n in ["void console_curl_set_nanodns(","int console_curl_nanodns(","static int console_curl_lookup("])+r'''
int main(void){struct in_addr a;assert(!console_curl_nanodns());
 assert(console_curl_lookup("youtube.com",&a)==11);assert(system_calls==1&&!nano_calls);
 console_curl_set_nanodns(1);assert(console_curl_nanodns()==1);assert(console_curl_lookup("youtube.com",&a)==22);
 assert(nano_calls==1&&system_calls==1);assert(!console_curl_lookup("127.0.0.1",&a));assert(nano_calls==1);
 console_curl_set_nanodns(0);assert(console_curl_lookup("youtube.com",&a)==11);
 console_curl_set_nanodns(42);assert(console_curl_nanodns()==1);
 puts("DNS mode: system default, explicit NanoDNS, switching and numeric bypass OK");}
'''
build=root/"build";build.mkdir(exist_ok=True)
out=build/"test-dns-mode.c";out.write_text(code);exe=build/"test-dns-mode"
subprocess.run(["cc","-std=c11","-Wall","-Wextra","-Werror",str(out),"-o",str(exe)],check=True)
subprocess.run([str(exe)],check=True)
