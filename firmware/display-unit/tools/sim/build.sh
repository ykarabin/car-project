#!/bin/sh
# Builds the host screenshot simulator and renders all scenes to tools/sim/out/*.png
# usage: tools/sim/build.sh   (needs clang; Pillow for PNG conversion is optional)
set -e
cd "$(dirname "$0")"
ROOT=../..
LV=$ROOT/managed_components/lvgl__lvgl
OBJ=build
mkdir -p $OBJ out
CFLAGS="-O2 -w -DCONFIG_DASH_DEV_DEMO_BUTTON=1 -DLV_CONF_INCLUDE_SIMPLE -I. -Istubs -I$LV -I$LV/src -I$ROOT/main -I$ROOT/main/ui -I$ROOT/components/rtc/include -I$ROOT/components/backlight/include -I$ROOT/components/comfort_master/include -I$ROOT/components/sensors/include -I$ROOT/main/assets -I$ROOT/../../shared/comfort_link"

HDRS="$ROOT/main $ROOT/components $ROOT/../../shared/comfort_link stubs"
SRCS="$(find $LV/src -name '*.c') $(ls $ROOT/main/ui/*.c) $(ls $ROOT/main/assets/*.c) sim_main.c comfort_master_stub.c rtc_stub.c backlight_stub.c sensors_stub.c $ROOT/../../shared/comfort_link/comfort_light.c"
echo "$SRCS" | tr ' ' '\n' | grep . | while read -r f; do
  o=$OBJ/$(echo "$f" | sed 's#[/.]#_#g').o
  if [ ! -f "$o" ] || [ "$f" -nt "$o" ] || [ lv_conf.h -nt "$o" ]; then echo "$f $o"
  # our sources also follow our headers (a changed struct must not leave stale objects)
  elif case $f in $LV/*) false ;; esac && [ -n "$(find $HDRS -name '*.h' -newer "$o" | head -1)" ]; then echo "$f $o"; fi
done | xargs -P 8 -n 2 sh -c 'cc '"$CFLAGS"' -c "$1" -o "$2"' _ 2>&1 | grep -v '^$' || true
# only the objects of today's sources: a renamed or deleted file must not stay linked
OBJS=$(echo "$SRCS" | tr ' ' '\n' | grep . | sed 's#[/.]#_#g; s#^#'$OBJ'/#; s#$#.o#')
cc -o $OBJ/sim $OBJS -lm
rm -f out/*.ppm out/*.png
./$OBJ/sim out
