#!/bin/sh
# Recompila o BOOTSKELL MC-1000 (TLOAD e BASIC LOAD+RUN).
# EXIGE ROM B + PL48 (48 KB): binario acima de 16 KB.
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
# Fitas geradas com --fast (declarado no README): carga rapida em
# emulador; para hardware real, recompilar sem -Cz--fast.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o bootskell src/bootskell.c
cp bootskell bootskell.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o bootskell-basic src/bootskell.c
cp bootskell-basic bootskell-basic.bin
ls -lh bootskell.bin bootskell.cas bootskell.wav \
       bootskell-basic.bin bootskell-basic.cas bootskell-basic.wav
