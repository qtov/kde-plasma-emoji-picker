#!/bin/sh
set -e

PREFIX="${CMAKE_INSTALL_PREFIX:-$HOME/.local}"

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$PREFIX"
cmake --build build -j
cmake --install build
