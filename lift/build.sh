#!/bin/sh
# Recompila o LIFT MC-1000 (TLOAD e BASIC LOAD+RUN).
# EXIGE ROM B + PL48 (48 KB). Usa o z88dk local do Freeway se existir.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o lift src/lift.c
cp lift lift.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o lift-basic src/lift.c
cp lift-basic lift-basic.bin
ls -lh lift.bin lift.cas lift.wav lift-basic.bin lift-basic.cas lift-basic.wav
