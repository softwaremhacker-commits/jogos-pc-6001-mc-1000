#!/bin/sh
# Recompila o TINY XEVIOUS MC-1000 (TLOAD e BASIC LOAD+RUN).
# Exige ROM B + PL48 (48 KB). Usa o z88dk local do projeto do
# Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o tiny-xevious src/tiny-xevious.c
cp tiny-xevious tiny-xevious.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o tiny-xevious-basic src/tiny-xevious.c
cp tiny-xevious-basic tiny-xevious-basic.bin
ls -lh tiny-xevious.bin tiny-xevious.cas tiny-xevious.wav \
       tiny-xevious-basic.bin tiny-xevious-basic.cas tiny-xevious-basic.wav
