#!/bin/sh
# Recompila o GOD HURRICANE MC-1000 (versao TLOAD e versao BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o god-hurricane src/god-hurricane.c
cp god-hurricane god-hurricane.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o god-hurricane-basic src/god-hurricane.c
cp god-hurricane-basic god-hurricane-basic.bin
ls -lh god-hurricane.bin god-hurricane.cas god-hurricane.wav \
       god-hurricane-basic.bin god-hurricane-basic.cas god-hurricane-basic.wav
