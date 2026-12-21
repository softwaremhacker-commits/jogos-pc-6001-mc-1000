#!/bin/sh
# Recompila o LODE RUNNER MC-1000 (TLOAD e BASIC LOAD+RUN).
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
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o lode-runner src/lode-runner.c
cp lode-runner lode-runner.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o lode-runner-basic src/lode-runner.c
cp lode-runner-basic lode-runner-basic.bin
ls -lh lode-runner.bin lode-runner.cas lode-runner.wav \
       lode-runner-basic.bin lode-runner-basic.cas lode-runner-basic.wav
