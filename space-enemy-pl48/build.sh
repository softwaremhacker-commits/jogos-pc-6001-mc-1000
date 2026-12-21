#!/bin/sh
# Recompila o SPACE ENEMY PL48 MC-1000 (TLOAD e BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o space-enemy-pl48 src/space-enemy-pl48.c
cp space-enemy-pl48 space-enemy-pl48.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o space-enemy-pl48-basic src/space-enemy-pl48.c
cp space-enemy-pl48-basic space-enemy-pl48-basic.bin
ls -lh space-enemy-pl48.bin space-enemy-pl48.cas space-enemy-pl48.wav \
       space-enemy-pl48-basic.bin space-enemy-pl48-basic.cas space-enemy-pl48-basic.wav
