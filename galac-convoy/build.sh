#!/bin/sh
# Recompila o GALAC CONVOY MC-1000 (versao TLOAD e versao BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o galac-convoy src/galac-convoy.c
cp galac-convoy galac-convoy.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o galac-convoy-basic src/galac-convoy.c
cp galac-convoy-basic galac-convoy-basic.bin
ls -lh galac-convoy.bin galac-convoy.cas galac-convoy.wav \
       galac-convoy-basic.bin galac-convoy-basic.cas galac-convoy-basic.wav
