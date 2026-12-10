#!/bin/bash

# Build and flash the firmware, then debug it with gdb through openocd.
# The target halts at main(); type "continue" to run, Ctrl-C to break.

main() {

  set -euo pipefail;

  cd "$( dirname "$0" )/..";

  run bin/flash.sh;

  bin/openocd.sh > firmware/build/openocd.log 2>&1 &
  local openocd_pid=$!;
  trap "kill $openocd_pid 2>/dev/null" EXIT;

  # Give openocd a moment to start listening for gdb (see the log if not)
  sleep 1;

  run gdb-multiarch -q firmware/build/jjsynth.elf \
    -ex "target extended-remote :3333" \
    -ex "monitor reset halt" \
    -ex "break main" \
    -ex "continue";

}

run() {

  echo "$@";

  "$@";

}

main "$@";
