#!/bin/sh
# Recompila o BREAK THROUGH MC-1000 (TLOAD e BASIC LOAD+RUN).
# EXIGE ROM B + PL48 (48 KB): o binario passa de 16 KB de proposito.
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o break-through src/break-through.c
cp break-through break-through.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o break-through-basic src/break-through.c
cp break-through-basic break-through-basic.bin
ls -lh break-through.bin break-through.cas break-through.wav \
       break-through-basic.bin break-through-basic.cas break-through-basic.wav
