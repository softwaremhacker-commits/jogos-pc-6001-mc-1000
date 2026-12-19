#!/bin/sh
# Recompila o POLICE & GANG MC-1000 (versao TLOAD e versao BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o police-gang src/police-gang.c
cp police-gang police-gang.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o police-gang-basic src/police-gang.c
cp police-gang-basic police-gang-basic.bin
ls -lh police-gang.bin police-gang.cas police-gang.wav \
       police-gang-basic.bin police-gang-basic.cas police-gang-basic.wav
