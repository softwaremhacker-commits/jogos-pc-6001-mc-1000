#!/bin/sh
# Recompila o 3D FLIGHT SIMULATOR MC-1000 (TLOAD e BASIC LOAD+RUN).
# EXIGE ROM B + PL48 (48 KB). Usa o z88dk local do Freeway se existir.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o 3d-flight-simulator src/3d-flight-simulator.c
cp 3d-flight-simulator 3d-flight-simulator.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o 3d-flight-simulator-basic src/3d-flight-simulator.c
cp 3d-flight-simulator-basic 3d-flight-simulator-basic.bin
ls -lh 3d-flight-simulator.bin 3d-flight-simulator.cas 3d-flight-simulator.wav \
       3d-flight-simulator-basic.bin 3d-flight-simulator-basic.cas 3d-flight-simulator-basic.wav
