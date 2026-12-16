#!/bin/sh
# Matchet's screen code must not define a name the NanoVNA-D firmware also defines. C links by name only:
# in the MATCHET_UI build, main.c's ui_init() once linked to Matchet's ui_init(ui_state_t *) and would have
# written through a stray pointer at boot, with no build error.
#   matchet/tools/check_clashes.sh build/obj build-matchet/obj
set -eu
if [ $# -ne 2 ]; then echo "usage: check_clashes.sh <stock obj dir> <matchet obj dir>" >&2; exit 2; fi
nm=arm-none-eabi-nm
tmp=$(mktemp -d)
trap 'rm -r "$tmp"' EXIT
for o in "$1"/*.o; do $nm -g --defined-only "$o" | awk '{print $3}'; done | sort -u > "$tmp/stock"
for name in text gfx screens controls cal_ranges tune font_body font_big tables restricted; do
  $nm -g --defined-only "$2/$name.o" | awk '{print $3}'
done | sort -u > "$tmp/matchet"
clashes=$(comm -12 "$tmp/stock" "$tmp/matchet")
if [ -n "$clashes" ]; then
  echo "Matchet's screens define names the firmware also defines: $clashes" >&2
  exit 1
fi
echo "ok: $(wc -l < "$tmp/matchet" | tr -d ' ') names in Matchet's screens, none in the firmware"
