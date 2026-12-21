#!/bin/sh
# Recompila o EGGY MC-1000 (TLOAD e BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o eggy src/eggy.c
cp eggy eggy.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o eggy-basic src/eggy.c
cp eggy-basic eggy-basic.bin
ls -lh eggy.bin eggy.cas eggy.wav \
       eggy-basic.bin eggy-basic.cas eggy-basic.wav
