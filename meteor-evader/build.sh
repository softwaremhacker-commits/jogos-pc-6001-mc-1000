#!/bin/sh
# Recompila o METEOR EVADER MC-1000 (versao TLOAD e versao BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o meteor-evader src/meteor-evader.c
cp meteor-evader meteor-evader.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o meteor-evader-basic src/meteor-evader.c
cp meteor-evader-basic meteor-evader-basic.bin
ls -lh meteor-evader.bin meteor-evader.cas meteor-evader.wav \
       meteor-evader-basic.bin meteor-evader-basic.cas meteor-evader-basic.wav
