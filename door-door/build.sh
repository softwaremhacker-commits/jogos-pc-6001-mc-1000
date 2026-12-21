#!/bin/sh
# Recompila o DOOR DOOR MC-1000 (TLOAD e BASIC LOAD+RUN).
# EXIGE ROM B + expansao PL48 (48 KB): o binario passa dos 16 KB
# da maquina base. Usa o z88dk local do projeto do Freeway se
# existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o door-door src/door-door.c
cp door-door door-door.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o door-door-basic src/door-door.c
cp door-door-basic door-door-basic.bin
ls -lh door-door.bin door-door.cas door-door.wav \
       door-door-basic.bin door-door-basic.cas door-door-basic.wav
