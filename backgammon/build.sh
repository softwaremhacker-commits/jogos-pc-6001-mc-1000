#!/bin/sh
# Recompila o BACKGAMMON MC-1000 (TLOAD e BASIC LOAD+RUN).
# EXIGE ROM B + PL48 (48 KB). Usa o z88dk local do projeto do
# Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o backgammon src/backgammon.c
cp backgammon backgammon.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o backgammon-basic src/backgammon.c
cp backgammon-basic backgammon-basic.bin
ls -lh backgammon.bin backgammon.cas backgammon.wav \
       backgammon-basic.bin backgammon-basic.cas backgammon-basic.wav
