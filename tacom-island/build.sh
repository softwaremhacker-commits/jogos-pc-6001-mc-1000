#!/bin/sh
# Recompila o TACOM ISLAND MC-1000 (TLOAD e BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o tacom-island src/tacom-island.c
cp tacom-island tacom-island.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o tacom-island-basic src/tacom-island.c
cp tacom-island-basic tacom-island-basic.bin
ls -lh tacom-island.bin tacom-island.cas tacom-island.wav \
       tacom-island-basic.bin tacom-island-basic.cas tacom-island-basic.wav
