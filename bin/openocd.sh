#!/bin/bash

# Run openocd for the STM32G431 with whichever debugger is plugged in: an
# ST-Link (USB vendor 0483, products 37xx) or else a CMSIS-DAP probe such as
# the WeAct Mini Debugger. Extra arguments are passed to openocd.
# Usage: bin/openocd.sh [openocd args...]

main() {

  set -euo pipefail;

  local interface=cmsis-dap;

  if lsusb | grep -qE 'ID 0483:37[0-9a-f]{2}'; then

    interface=stlink;

  fi

  run openocd -f "interface/$interface.cfg" -f target/stm32g4x.cfg "$@";

}

run() {

  echo "$@";

  "$@";

}

main "$@";
