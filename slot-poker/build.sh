#!/bin/sh
# Recompila o SLOT POKER MC-1000 (TLOAD gaming e BASIC LOAD+RUN).
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o slot-poker src/slot-poker.c
cp slot-poker slot-poker.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o slot-poker-basic src/slot-poker.c
cp slot-poker-basic slot-poker-basic.bin
ls -lh slot-poker.bin slot-poker.cas slot-poker.wav slot-poker-basic.bin slot-poker-basic.cas slot-poker-basic.wav
