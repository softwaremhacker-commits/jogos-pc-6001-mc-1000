#!/bin/sh
# Recompila o PRO RACER MC-1000 (TLOAD gaming e BASIC LOAD+RUN).
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o pro-racer src/pro-racer.c
cp pro-racer pro-racer.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o pro-racer-basic src/pro-racer.c
cp pro-racer-basic pro-racer-basic.bin
ls -lh pro-racer.bin pro-racer.cas pro-racer.wav pro-racer-basic.bin pro-racer-basic.cas pro-racer-basic.wav
