#!/bin/sh
# Recompila o PACK'N BOY MC-1000 (versao TLOAD e versao BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o packn-boy src/packn-boy.c
cp packn-boy packn-boy.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o packn-boy-basic src/packn-boy.c
cp packn-boy-basic packn-boy-basic.bin
ls -lh packn-boy.bin packn-boy.cas packn-boy.wav \
       packn-boy-basic.bin packn-boy-basic.cas packn-boy-basic.wav
