#!/usr/bin/env bash
# Instala lo necesario en Ubuntu 24.04 y compila en build/.
set -euo pipefail
cd "$(dirname "$0")/.."
sudo apt-get update -qq
sudo apt-get install -y -qq cmake ninja-build libcurl4-openssl-dev nlohmann-json3-dev
cmake -S . -B build -G Ninja -DSUBIDA_WERROR=ON
cmake --build build
