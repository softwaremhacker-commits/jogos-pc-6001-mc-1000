#!/bin/sh
# Recompila o STAR COMMAND SIGMA MC-1000 (versao TLOAD e versao BASIC LOAD+RUN).
# Usa o z88dk local do projeto do Freeway se existir, senao o do PATH.
set -e
cd "$(dirname "$0")"
if [ -x ../freeway-mc1000/tools/z88dk/bin/zcc ]; then
    Z88DK_HOME="$PWD/../freeway-mc1000/tools/z88dk"
    PATH="$Z88DK_HOME/bin:$PATH"
    ZCCCFG="$Z88DK_HOME/lib/config"
    export Z88DK_HOME PATH ZCCCFG
fi
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o star-command-sigma src/star-command-sigma.c
cp star-command-sigma star-command-sigma.bin
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o star-command-sigma-basic src/star-command-sigma.c
cp star-command-sigma-basic star-command-sigma-basic.bin
ls -lh star-command-sigma.bin star-command-sigma.cas star-command-sigma.wav \
       star-command-sigma-basic.bin star-command-sigma-basic.cas star-command-sigma-basic.wav
