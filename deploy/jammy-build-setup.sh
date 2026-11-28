#!/bin/bash
# Einmaliges Setup des Build-Images (laeuft im ubuntu:22.04-Container als root).
# Wird von scripts/build-str2str.sh ueber docker create/start/commit genutzt,
# weil `docker build` in diesem LXC kein --dns kennt.
set -euo pipefail

export DEBIAN_FRONTEND=noninteractive

# Minimal-Image: universe fuer BLAS/LAPACK sicherstellen
sed -i '/^deb /{/universe/!s/ main restricted$/ main restricted universe/}' /etc/apt/sources.list

apt-get -o Acquire::ForceIPv4=true update -qq
apt-get -o Acquire::ForceIPv4=true install -y -qq \
    build-essential cmake libjson-c-dev libblas-dev liblapack-dev
rm -rf /var/lib/apt/lists/*
