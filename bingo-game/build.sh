#!/bin/sh
# Recompila o BINGO GAME MC-1000 (TLOAD gaming e BASIC LOAD+RUN).
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o bingo-game src/bingo-game.c
cp bingo-game bingo-game.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o bingo-game-basic src/bingo-game.c
cp bingo-game-basic bingo-game-basic.bin
ls -lh bingo-game.bin bingo-game.cas bingo-game.wav bingo-game-basic.bin bingo-game-basic.cas bingo-game-basic.wav
