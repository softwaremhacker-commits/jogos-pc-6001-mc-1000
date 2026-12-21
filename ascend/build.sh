#!/bin/sh
# Recompila o ASCEND MC-1000 (TLOAD e BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o ascend src/ascend.c
cp ascend ascend.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o ascend-basic src/ascend.c
cp ascend-basic ascend-basic.bin
ls -lh ascend.bin ascend.cas ascend.wav \
       ascend-basic.bin ascend-basic.cas ascend-basic.wav
