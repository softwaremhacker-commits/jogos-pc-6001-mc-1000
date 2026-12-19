#!/bin/sh
# Recompila o SPACE SATAN 1 MC-1000 (versao TLOAD e versao BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o space-satan src/space-satan.c
cp space-satan space-satan.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o space-satan-basic src/space-satan.c
cp space-satan-basic space-satan-basic.bin
ls -lh space-satan.bin space-satan.cas space-satan.wav \
       space-satan-basic.bin space-satan-basic.cas space-satan-basic.wav
