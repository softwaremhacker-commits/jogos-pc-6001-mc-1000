#!/bin/sh
# Recompila o 3D ASTEROID FIRE MC-1000 (TLOAD e BASIC LOAD+RUN).
# EXIGE ROM B + PL48 (48 KB). Usa o z88dk local do projeto do
# Freeway se existir, senao o do PATH.
# O WAV usa --fast (emulador); para hardware real, gerar sem.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o 3d-asteroid-fire src/3d-asteroid-fire.c
cp 3d-asteroid-fire 3d-asteroid-fire.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o 3d-asteroid-fire-basic src/3d-asteroid-fire.c
cp 3d-asteroid-fire-basic 3d-asteroid-fire-basic.bin
ls -lh 3d-asteroid-fire.bin 3d-asteroid-fire.cas 3d-asteroid-fire.wav \
       3d-asteroid-fire-basic.bin 3d-asteroid-fire-basic.cas 3d-asteroid-fire-basic.wav
