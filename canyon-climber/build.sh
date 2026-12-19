#!/bin/sh
# Recompila o CANYON CLIMBER MC-1000 (TLOAD e BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o canyon-climber src/canyon-climber.c
cp canyon-climber canyon-climber.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o canyon-climber-basic src/canyon-climber.c
cp canyon-climber-basic canyon-climber-basic.bin
ls -lh canyon-climber.bin canyon-climber.cas canyon-climber.wav \
       canyon-climber-basic.bin canyon-climber-basic.cas canyon-climber-basic.wav
