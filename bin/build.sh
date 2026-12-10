#!/bin/bash

# Build the firmware into firmware/build/jjsynth.elf
# Usage: bin/build.sh [Debug|Release]

main() {

  set -euo pipefail;

  cd "$( dirname "$0" )/..";

  local build_type="${1:-Debug}";

  if [ ! -f lib/cmsis-device-g4/Include/stm32g4xx.h ]; then

    run git submodule update --init --depth 1;

  fi

  run cmake -S firmware -B firmware/build -DCMAKE_BUILD_TYPE="$build_type";

  run cmake --build firmware/build -j "$( nproc )";

}

run() {

  echo "$@";

  "$@";

}

main "$@";
