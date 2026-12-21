#!/bin/sh
# Recompila o POWERED KNIGHT MC-1000 (TLOAD e BASIC LOAD+RUN).
# EXIGE ROM B + PL48 (48 KB) para jogar (conjunto PC 6001 - PL48).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
# -Cz--fast: fitas rapidas para emulador; para hardware real,
# recompilar sem --fast.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o powered-knight src/powered-knight.c
cp powered-knight powered-knight.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o powered-knight-basic src/powered-knight.c
cp powered-knight-basic powered-knight-basic.bin
ls -lh powered-knight.bin powered-knight.cas powered-knight.wav \
       powered-knight-basic.bin powered-knight-basic.cas powered-knight-basic.wav
