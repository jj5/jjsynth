#!/bin/bash

# ALSA sequencer port, for aplaymidi (see aplaymidi -l); by client name as
# the client number can change
SEQ_PORT=jjsynth:0

# Raw MIDI device, for amidi (see amidi -l); looked up by name as the card
# number changes between plugs
RAW_PORT=$(amidi -l | awk '/jjsynth/ { print $2; exit }')

# aplaymidi doesn't silence the synth when interrupted, so send CC 123
# (All Notes Off) and CC 120 (All Sound Off) on all 16 channels
panic() {
  [ -n "$RAW_PORT" ] || return
  local msg="" c
  for c in 0 1 2 3 4 5 6 7 8 9 A B C D E F; do
    msg+="B$c 7B 00 B$c 78 00 "
  done
  amidi -p "$RAW_PORT" -S "$msg"
}

trap 'panic' INT

main() {

  run aconnect -l

  #run aplaymidi -p "$SEQ_PORT" midi/eye-of-the-tiger-melody.mid;
  run aplaymidi -p "$SEQ_PORT" midi/eye-of-the-tiger.mid;

}

run() {

  echo "$@";

  "$@";

}

main "$@";
