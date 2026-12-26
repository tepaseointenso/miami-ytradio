# Miami YTRadio's iFruit app (a FruitBasket app: github.com/hadobedo/FruitBasket, the FruitBasket submodule here:
# git submodule update --init). It controls the radio payload over 127.0.0.1:9201 and never touches the game itself.
#   make            build/miami_ytradio.elf (the phone app alone)
#   make release    build/install-miami_ytradio.elf: an installer of the phone app alone, for testing
# Users don't install it themselves: tools/build.sh builds it and the radio carries it (src/phoneapp.cpp), putting it in
# FruitBasket only on consoles that have FruitBasket.
APP := miami_ytradio
APP_CFLAGS := -I../vendor/yt/third_party/yyjson
APP_SRCS := radio.c art.c ../vendor/yt/third_party/yyjson/yyjson.c

include FruitBasket/sdk/app.mk

$(B)/stations_gen.h: stations.py ../src/stations.h
	python3 stations.py $@

$(B)/$(APP).elf: $(B)/stations_gen.h radio.h
