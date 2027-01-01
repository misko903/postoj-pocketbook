#!/bin/bash
# The application on a PC, with the folder STORAGE in the place of the storage of the reader.
#   PBSDK=~/sdk/SDK-B288 STORAGE=/tmp/reader tools/simulator/build.sh
#   SIM_WEB=<folder of web.py> NACHBAU_FONTS=<folder with Roboto-Regular.ttf, Roboto-Bold.ttf> NACHBAU_SKRIPT=<script> build/sim
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build
INC=(-isystem "$PBSDK/usr/arm-obreey-linux-gnueabi/sysroot/usr/local/include" $(pkg-config --cflags freetype2))
gcc -w -O1 -g "${INC[@]}" -c tools/simulator/inkview_nachbau.c -o build/nachbau.o
g++ -std=c++14 -O1 -g -Wall -Wextra -fsanitize=address,undefined "${INC[@]}" -Isrc/core -Isrc/net -Isrc/ui -isystem third_party/stb \
    -DPJ_SIM -DPJ_VERSION='"sim"' -DPJ_STORAGE="\"$STORAGE\"" \
    src/ui/*.cpp src/net/*.cpp src/core/*.cpp tools/simulator/extras.cpp build/nachbau.o \
    -o build/sim $(pkg-config --libs freetype2) -rdynamic -ldl -lcurl -lpthread -lm
