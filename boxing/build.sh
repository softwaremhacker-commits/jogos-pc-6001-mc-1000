#!/bin/sh
# Recompila o BOXING MC-1000 (TLOAD e BASIC LOAD+RUN).
# EXIGE ROM B + expansao PL48 (48 KB).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o boxing src/boxing.c
cp boxing boxing.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o boxing-basic src/boxing.c
cp boxing-basic boxing-basic.bin
ls -lh boxing.bin boxing.cas boxing.wav \
       boxing-basic.bin boxing-basic.cas boxing-basic.wav
