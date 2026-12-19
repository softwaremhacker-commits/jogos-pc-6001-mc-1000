#!/bin/sh
# Recompila o STEAL ALIEN MC-1000 (TLOAD e BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o steal-alien src/steal-alien.c
cp steal-alien steal-alien.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o steal-alien-basic src/steal-alien.c
cp steal-alien-basic steal-alien-basic.bin
ls -lh steal-alien.bin steal-alien.cas steal-alien.wav \
       steal-alien-basic.bin steal-alien-basic.cas steal-alien-basic.wav
