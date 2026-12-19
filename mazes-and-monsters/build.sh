#!/bin/sh
# Recompila o MAZES & MONSTROS MC-1000 (versao TLOAD e versao BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o mazes-and-monsters src/mazes-and-monsters.c
cp mazes-and-monsters mazes-and-monsters.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o mazes-and-monsters-basic src/mazes-and-monsters.c
cp mazes-and-monsters-basic mazes-and-monsters-basic.bin
ls -lh mazes-and-monsters.bin mazes-and-monsters.cas mazes-and-monsters.wav \
       mazes-and-monsters-basic.bin mazes-and-monsters-basic.cas mazes-and-monsters-basic.wav
