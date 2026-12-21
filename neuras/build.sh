#!/bin/sh
# Recompila o NEURAS MC-1000 (TLOAD e BASIC LOAD+RUN).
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
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o neuras src/neuras.c
cp neuras neuras.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o neuras-basic src/neuras.c
cp neuras-basic neuras-basic.bin
ls -lh neuras.bin neuras.cas neuras.wav \
       neuras-basic.bin neuras-basic.cas neuras-basic.wav
