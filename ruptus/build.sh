#!/bin/sh
# Recompila o RUPTUS MC-1000 (TLOAD e BASIC LOAD+RUN).
# EXIGE ROM B + PL48 (48 KB). Usa o z88dk local do Freeway se existir.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o ruptus src/ruptus.c
cp ruptus ruptus.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o ruptus-basic src/ruptus.c
cp ruptus-basic ruptus-basic.bin
ls -lh ruptus.bin ruptus.cas ruptus.wav \
       ruptus-basic.bin ruptus-basic.cas ruptus-basic.wav
