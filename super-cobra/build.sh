#!/bin/sh
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o super-cobra src/super-cobra.c
cp super-cobra super-cobra.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o super-cobra-basic src/super-cobra.c
cp super-cobra-basic super-cobra-basic.bin
ls -lh super-cobra.bin super-cobra.cas super-cobra.wav super-cobra-basic.bin super-cobra-basic.cas super-cobra-basic.wav
