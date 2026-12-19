#!/bin/sh
# Recompila o CAR RACE MC-1000 (TLOAD gaming e BASIC LOAD+RUN).
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o car-race src/car-race.c
cp car-race car-race.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o car-race-basic src/car-race.c
cp car-race-basic car-race-basic.bin
ls -lh car-race.bin car-race.cas car-race.wav car-race-basic.bin car-race-basic.cas car-race-basic.wav
