#!/bin/sh
# Recompila o COSMIC REVO MC-1000 (versao TLOAD e versao BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o cosmic-revo src/cosmic-revo.c
cp cosmic-revo cosmic-revo.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o cosmic-revo-basic src/cosmic-revo.c
cp cosmic-revo-basic cosmic-revo-basic.bin
ls -lh cosmic-revo.bin cosmic-revo.cas cosmic-revo.wav \
       cosmic-revo-basic.bin cosmic-revo-basic.cas cosmic-revo-basic.wav
