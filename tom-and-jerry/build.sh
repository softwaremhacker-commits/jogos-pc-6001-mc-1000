#!/bin/sh
# Recompila o TOM AND JERRY MC-1000 (TLOAD e BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o tom-and-jerry src/tom-and-jerry.c
cp tom-and-jerry tom-and-jerry.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o tom-and-jerry-basic src/tom-and-jerry.c
cp tom-and-jerry-basic tom-and-jerry-basic.bin
ls -lh tom-and-jerry.bin tom-and-jerry.cas tom-and-jerry.wav \
       tom-and-jerry-basic.bin tom-and-jerry-basic.cas tom-and-jerry-basic.wav
