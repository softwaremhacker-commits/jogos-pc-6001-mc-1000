#!/bin/sh
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o scramble src/scramble.c
cp scramble scramble.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o scramble-basic src/scramble.c
cp scramble-basic scramble-basic.bin
ls -lh scramble.bin scramble.cas scramble.wav scramble-basic.bin scramble-basic.cas scramble-basic.wav
