#!/usr/bin/env bash
# Builds web/game.wasm (needs emcc: `source ~/emsdk/emsdk_env.sh`).
set -euo pipefail
cd "$(dirname "$0")"
emcc wasm.cpp -std=c++20 -O3 -flto --no-entry -sSTANDALONE_WASM -sALLOW_MEMORY_GROWTH \
  -sEXPORTED_FUNCTIONS=_history,_solve -o game.wasm
ls -l game.wasm
