#!/bin/sh
# Recompila o JINTORI GAME MC-1000 (TLOAD e BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o jintori src/jintori.c
cp jintori jintori.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o jintori-basic src/jintori.c
cp jintori-basic jintori-basic.bin
ls -lh jintori.bin jintori.cas jintori.wav \
       jintori-basic.bin jintori-basic.cas jintori-basic.wav
