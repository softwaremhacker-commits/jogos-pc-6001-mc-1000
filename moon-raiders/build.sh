#!/bin/sh
# Recompila o MOON RAIDERS MC-1000 (TLOAD e BASIC LOAD+RUN).
# EXIGE ROM B + PL48 (48 KB). Usa o z88dk local do Freeway se existir.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o moon-raiders src/moon-raiders.c
cp moon-raiders moon-raiders.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o moon-raiders-basic src/moon-raiders.c
cp moon-raiders-basic moon-raiders-basic.bin
ls -lh moon-raiders.bin moon-raiders.cas moon-raiders.wav \
       moon-raiders-basic.bin moon-raiders-basic.cas moon-raiders-basic.wav
