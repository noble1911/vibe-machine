#!/bin/sh
set -eu
cc -O2 -Wall -Wextra -Isource sharing/check.c source/share_pack.c source/songs.c \
  source/storage.c source/crew.c source/shots.c source/sampler.c source/music.c \
  source/synthedit.c source/drums.c -lm -o "$1"
