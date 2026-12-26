#!/bin/bash
# Host test of choosing songs with a slow YouTube (tests/test_choose.cpp). What the test never calls is linked to a stub.
set -e; cd "$(dirname "$0")/.."; o=$(mktemp -d); trap 'rm -rf "$o"' EXIT
xcrun clang -c -O1 vendor/yt/third_party/yyjson/yyjson.c -I vendor/yt -o "$o/yy.o"
xcrun clang++ -std=c++20 -O1 -w -DVI_YTM_HOST -I src -I vendor/yt -I build -c ${1:+-DMAIN_CPP="\"$1\""} tests/test_choose.cpp -o "$o/t.o"
xcrun clang++ -std=c++20 -I vendor/yt -c vendor/yt/yt/log.cpp -o "$o/log.o"
(xcrun clang++ "$o"/*.o -lcurl -o "$o/t" 2>&1 || true) | sed -n 's/^ *"\(.*\)", referenced from:$/\1/p' >"$o/undef"
xcrun nm -u "$o/t.o" | while read -r s; do d=$(echo "$s" | c++filt); grep -qxF -- "$d" "$o/undef" || grep -qxF -- "$s" "$o/undef" && printf '.globl %s\n.p2align 2\n%s: mov x0,#0\n ret\n' "$s" "$s"; done >"$o/stub.s" || true
xcrun clang -c "$o/stub.s" -o "$o/stub.o"; xcrun clang++ "$o"/*.o -lcurl -o "$o/t"; "$o/t"
