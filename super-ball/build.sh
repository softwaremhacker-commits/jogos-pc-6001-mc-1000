#!/bin/sh
# Recompila o SUPER BALL MC-1000 (TLOAD e BASIC LOAD+RUN).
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
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o super-ball src/super-ball.c
cp super-ball super-ball.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o super-ball-basic src/super-ball.c
cp super-ball-basic super-ball-basic.bin
ls -lh super-ball.bin super-ball.cas super-ball.wav \
       super-ball-basic.bin super-ball-basic.cas super-ball-basic.wav
