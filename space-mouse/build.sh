#!/bin/sh
# Recompila o SPACE MOUSE MC-1000 (TLOAD e BASIC LOAD+RUN).
# EXIGE ROM B + PL48 (48 KB): o binario passa de 16 KB.
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o space-mouse src/space-mouse.c
cp space-mouse space-mouse.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o space-mouse-basic src/space-mouse.c
cp space-mouse-basic space-mouse-basic.bin
ls -lh space-mouse.bin space-mouse.cas space-mouse.wav \
       space-mouse-basic.bin space-mouse-basic.cas space-mouse-basic.wav
