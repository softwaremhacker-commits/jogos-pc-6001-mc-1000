#!/bin/sh
# Recompila o SHUT THE BOX MC-1000 (TLOAD e BASIC LOAD+RUN).
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o shut-the-box src/shut-the-box.c
cp shut-the-box shut-the-box.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o shut-the-box-basic src/shut-the-box.c
cp shut-the-box-basic shut-the-box-basic.bin
ls -lh shut-the-box.bin shut-the-box.cas shut-the-box.wav \
       shut-the-box-basic.bin shut-the-box-basic.cas shut-the-box-basic.wav
