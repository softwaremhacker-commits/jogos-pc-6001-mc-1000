#!/bin/sh
# Recompila o IMPETUS MC-1000 (TLOAD e BASIC LOAD+RUN). EXIGE PL48+ROM B.
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O2 -Cz--audio -Cz--fast -o impetus src/impetus.c
cp impetus impetus.bin
zcc +mc1000 -create-app -m -O2 -Cz--audio -Cz--fast -o impetus-basic src/impetus.c
cp impetus-basic impetus-basic.bin
ls -lh impetus.bin impetus.cas impetus.wav impetus-basic.bin impetus-basic.cas impetus-basic.wav
