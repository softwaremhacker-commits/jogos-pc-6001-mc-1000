#!/bin/sh
# Recompila o LODE RUNNER RG6 MC-1000 (grade larga 32x14) (TLOAD e BASIC LOAD+RUN).
# EXIGE PL48 (48 KB) + ROM B: o binario passa dos 16 KB da base.
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o lode-runner-rg6 src/lode-runner-rg6.c
cp lode-runner-rg6 lode-runner-rg6.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o lode-runner-rg6-basic src/lode-runner-rg6.c
cp lode-runner-rg6-basic lode-runner-rg6-basic.bin
ls -lh lode-runner-rg6.bin lode-runner-rg6.cas lode-runner-rg6.wav \
       lode-runner-rg6-basic.bin lode-runner-rg6-basic.cas lode-runner-rg6-basic.wav
