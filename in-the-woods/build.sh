#!/bin/sh
# Recompila o IN THE WOODS MC-1000 (versao TLOAD e versao BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o in-the-woods src/in-the-woods.c
cp in-the-woods in-the-woods.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o in-the-woods-basic src/in-the-woods.c
cp in-the-woods-basic in-the-woods-basic.bin
ls -lh in-the-woods.bin in-the-woods.cas in-the-woods.wav \
       in-the-woods-basic.bin in-the-woods-basic.cas in-the-woods-basic.wav
