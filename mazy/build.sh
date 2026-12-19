#!/bin/sh
# Recompila o MAZY MC-1000 (versao TLOAD e versao BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o mazy src/mazy.c
cp mazy mazy.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o mazy-basic src/mazy.c
cp mazy-basic mazy-basic.bin
ls -lh mazy.bin mazy.cas mazy.wav \
       mazy-basic.bin mazy-basic.cas mazy-basic.wav
