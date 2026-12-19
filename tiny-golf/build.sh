#!/bin/sh
# Recompila o TINY GOLF MC-1000 (TLOAD e BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o tiny-golf src/tiny-golf.c
cp tiny-golf tiny-golf.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o tiny-golf-basic src/tiny-golf.c
cp tiny-golf-basic tiny-golf-basic.bin
ls -lh tiny-golf.bin tiny-golf.cas tiny-golf.wav \
       tiny-golf-basic.bin tiny-golf-basic.cas tiny-golf-basic.wav
