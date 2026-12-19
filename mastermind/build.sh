#!/bin/sh
# Recompila o MASTERMIND MC-1000 (versao TLOAD e versao BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o mastermind src/mastermind.c
cp mastermind mastermind.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o mastermind-basic src/mastermind.c
cp mastermind-basic mastermind-basic.bin
ls -lh mastermind.bin mastermind.cas mastermind.wav \
       mastermind-basic.bin mastermind-basic.cas mastermind-basic.wav
