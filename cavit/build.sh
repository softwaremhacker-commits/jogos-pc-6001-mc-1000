#!/bin/sh
# Recompila o CAVIT MC-1000 (TLOAD e BASIC LOAD+RUN).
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
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o cavit src/cavit.c
cp cavit cavit.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o cavit-basic src/cavit.c
cp cavit-basic cavit-basic.bin
ls -lh cavit.bin cavit.cas cavit.wav cavit-basic.bin cavit-basic.cas cavit-basic.wav
