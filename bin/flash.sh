#!/bin/bash

# Build the firmware and program it into the STM32G431 through the debugger

main() {

  set -euo pipefail;

  cd "$( dirname "$0" )/..";

  run bin/build.sh "$@";

  run bin/openocd.sh -c "program firmware/build/jjsynth.elf verify reset exit";

}

run() {

  echo "$@";

  "$@";

}

main "$@";
