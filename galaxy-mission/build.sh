#!/bin/sh
# Recompila o GALAXY MISSION MC-1000 (TLOAD e BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o galaxy-mission src/galaxy-mission.c
cp galaxy-mission galaxy-mission.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o galaxy-mission-basic src/galaxy-mission.c
cp galaxy-mission-basic galaxy-mission-basic.bin
ls -lh galaxy-mission.bin galaxy-mission.cas galaxy-mission.wav \
       galaxy-mission-basic.bin galaxy-mission-basic.cas galaxy-mission-basic.wav
