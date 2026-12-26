#!/bin/bash
# Runs phone/app.c on FruitBasket's desktop phone (needs phone/build from tools/build.sh, and a C compiler).
# tests/test_phone_explore.sh [another app.c]
set -euo pipefail
cd "$(dirname "$0")/.."
FB=phone/FruitBasket/sdk; out=$(mktemp -d); trap 'rm -rf "$out"' EXIT
inc="-std=gnu11 -O1 -w -I$FB/runtime -Iphone/build -I$FB/desktop -Iphone"
cc $inc -Dphone_card_show=test_card_show -c -o "$out/app.o" "${1:-phone/app.c}"   # (the desktop phone drops the card's state)
cc $inc -o "$out/t" $FB/desktop/phone.c "$out/app.o" tests/test_phone_explore.c -pthread
"$out/t"
