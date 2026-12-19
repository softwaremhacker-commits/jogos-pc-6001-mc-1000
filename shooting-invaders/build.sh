#!/bin/sh
# Recompila o SHOOTING INVADERS MC-1000 (TLOAD e BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o shooting-invaders src/shooting-invaders.c
cp shooting-invaders shooting-invaders.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o shooting-invaders-basic src/shooting-invaders.c
cp shooting-invaders-basic shooting-invaders-basic.bin
ls -lh shooting-invaders.bin shooting-invaders.cas shooting-invaders.wav \
       shooting-invaders-basic.bin shooting-invaders-basic.cas shooting-invaders-basic.wav
