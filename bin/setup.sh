#!/bin/bash

main() {

  set -euo pipefail;

  run sudo apt install openocd libnewlib-arm-none-eabi gdb-multiarch

}

run() {

  echo "$@";

  "$@";

}

main "$@";
