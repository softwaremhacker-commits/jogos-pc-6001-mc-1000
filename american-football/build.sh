#!/bin/sh
# Recompila o AMERICAN FOOTBALL MC-1000 (TLOAD e BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o american-football src/american-football.c
cp american-football american-football.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o american-football-basic src/american-football.c
cp american-football-basic american-football-basic.bin
ls -lh american-football.bin american-football.cas american-football.wav \
       american-football-basic.bin american-football-basic.cas american-football-basic.wav
