#!/bin/sh
# Recompila o BATTLOT MC-1000 PL48 (TLOAD e BASIC LOAD+RUN).
# EXIGE ROM B + PL48. Usa o z88dk local do projeto do Freeway
# se existir, senao o do PATH. WAV com --fast (emulador).
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o battlot src/battlot.c
cp battlot battlot.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o battlot-basic src/battlot.c
cp battlot-basic battlot-basic.bin
ls -lh battlot.bin battlot.cas battlot.wav \
       battlot-basic.bin battlot-basic.cas battlot-basic.wav
