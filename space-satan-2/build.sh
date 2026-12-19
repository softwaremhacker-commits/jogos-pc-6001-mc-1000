#!/bin/sh
# Recompila o SPACE SATAN 2 MC-1000 (versao TLOAD e versao BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o space-satan-2 src/space-satan-2.c
cp space-satan-2 space-satan-2.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o space-satan-2-basic src/space-satan-2.c
cp space-satan-2-basic space-satan-2-basic.bin
ls -lh space-satan-2.bin space-satan-2.cas space-satan-2.wav \
       space-satan-2-basic.bin space-satan-2-basic.cas space-satan-2-basic.wav
