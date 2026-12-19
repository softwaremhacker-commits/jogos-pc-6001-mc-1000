#!/bin/sh
# Recompila o HIGH SPEED BARRICADE MC-1000 (versao TLOAD e
# versao BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o high-speed-barricade src/high-speed-barricade.c
cp high-speed-barricade high-speed-barricade.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o high-speed-barricade-basic src/high-speed-barricade.c
cp high-speed-barricade-basic high-speed-barricade-basic.bin
ls -lh high-speed-barricade.bin high-speed-barricade.cas high-speed-barricade.wav \
       high-speed-barricade-basic.bin high-speed-barricade-basic.cas high-speed-barricade-basic.wav
