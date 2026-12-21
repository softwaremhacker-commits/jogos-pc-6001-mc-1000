#!/bin/sh
# Recompila o TAKE OVER MC-1000 (TLOAD e BASIC LOAD+RUN).
# EXIGE ROM B + PL48 (48 KB). Usa o z88dk local do Freeway se existir.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o take-over src/take-over.c
cp take-over take-over.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o take-over-basic src/take-over.c
cp take-over-basic take-over-basic.bin
ls -lh take-over.bin take-over.cas take-over.wav \
       take-over-basic.bin take-over-basic.cas take-over-basic.wav
