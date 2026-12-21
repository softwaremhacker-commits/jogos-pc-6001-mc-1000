#!/bin/sh
# Recompila o SLENDER ISLAND MC-1000 (TLOAD e BASIC LOAD+RUN).
# EXIGE ROM B + PL48 (48 KB) - conjunto "PC 6001 - PL48 + MC 1000".
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o slender-island src/slender-island.c
cp slender-island slender-island.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o slender-island-basic src/slender-island.c
cp slender-island-basic slender-island-basic.bin
ls -lh slender-island.bin slender-island.cas slender-island.wav \
       slender-island-basic.bin slender-island-basic.cas slender-island-basic.wav
