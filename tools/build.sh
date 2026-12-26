#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
: "${PS5_PAYLOAD_SDK:?Set PS5_PAYLOAD_SDK}"
: "${RADIO_PORTS:?Set RADIO_PORTS}"
: "${FFMPEG_MIN:?Set FFMPEG_MIN (audio-only FFmpeg, see tools/build-ffmpeg.sh)}"
CALLER_PATH=$PATH   # the phone app's python3 (numpy, Pillow) is the caller's
export PATH=/opt/homebrew/opt/llvm/bin:/opt/homebrew/opt/lld/bin:/opt/homebrew/bin:$PATH
export LLVM_CONFIG=/opt/homebrew/opt/llvm/bin/llvm-config
mkdir -p build
# the optional iFruit phone app (phone/, needs the FruitBasket submodule and python3 with numpy + Pillow), carried in the
# radio and installed only where FruitBasket is (src/phoneapp.cpp). NO_PHONE_APP=1: a radio without it
if [ "${NO_PHONE_APP:-0}" = 1 ]; then python3 tools/embed_phone_app.py build/phone_app_gen.h
else
 [ -f phone/FruitBasket/sdk/app.mk ] || { echo "phone/FruitBasket is missing: git submodule update --init phone/FruitBasket (or NO_PHONE_APP=1)"; exit 1; }
 PATH="$CALLER_PATH:$PATH" make -C phone
 PATH="$CALLER_PATH:$PATH" python3 tools/embed_phone_app.py build/phone_app_gen.h phone/build/miami_ytradio.elf phone/build/app.json
fi
cc="$PS5_PAYLOAD_SDK/bin/prospero-clang"
cxx="$PS5_PAYLOAD_SDK/bin/prospero-clang++"
"$cc" -O2 -I"$RADIO_PORTS/include" -I src -c src/console_curl.c -o build/curl_compat.o
"$cc" -O2 -I vendor/yt -c vendor/yt/third_party/yyjson/yyjson.c -o build/yyjson.o
"$cc" -O2 -I src -c src/lang.c -o build/lang.o
"$cc" -O2 -c vendor/qrcodegen/qrcodegen.c -o build/qrcodegen.o
"$cc" -O2 ${RADIO_CFLAGS:-} -I vendor/vipatch -I src -c src/radio_game.c -o build/radio_game.o
"$cxx" -std=c++20 -O2 -ffunction-sections -fdata-sections -I"$FFMPEG_MIN/include" -I vendor/yt -I"$RADIO_PORTS/include" -I src -I build \
 src/main.cpp src/netcheck.cpp src/cover.cpp src/homeapp.cpp src/phoneapp.cpp src/account.cpp src/source.cpp src/decode.cpp src/http_curl.cpp vendor/yt/yt/{types,http,innertube,decipher,log,auth}.cpp \
 build/curl_compat.o build/yyjson.o build/radio_game.o build/lang.o build/qrcodegen.o -L"$FFMPEG_MIN/lib" -L"$RADIO_PORTS/lib" \
 -Wl,--start-group -lavformat -lavcodec -lswresample -lavutil -lturbojpeg -lcurl -lpsl -lssl -lcrypto -lzstd -lz -liconv -Wl,--end-group -lSceIpmi -lSceUserService -lSceSystemService -Wl,--wrap=fcntl \
 -Wl,--gc-sections -Wl,--strip-debug -o "${OUT_ELF:-build/miami-ytradio.elf}"
