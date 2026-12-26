#!/bin/bash
# Bakes one simulation (retrying: Blender 4.0's gas bake sometimes fails on a
# fresh cache), then renders its flipbook. Usage: tools/fire/bake.sh NAME WORK_DIR OUT_DIR [--preview]
# On Ubuntu's Blender package set MANTA_SHIM=path/to/manta_shim.so (README.md).
here=$(cd "$(dirname "$0")" && pwd)
name=$1; work=$2; out=$3; shift 3
for try in 1 2 3 4 5 6; do
  rm -rf "$work/$name"
  mkdir -p "$work/$name/tmp"
  export TMPDIR="$work/$name/tmp" # Blender's default fluid cache folder (see bake_fire.py)
  ${MANTA_SHIM:+env LD_PRELOAD=$MANTA_SHIM} blender -b --factory-startup --python "$here/bake_fire.py" -- "$name" "$work/$name" "$@" 2>&1 | grep "\[fire\]" && \
    ls "$work/$name/cache/data/density_"* > /dev/null 2>&1 && break
  echo "bake failed, retrying ($try)"
done
smoke=; [ "$name" = plume ] && smoke=--smoke # (the smoke column: soot lit by sun, sky and fire)
python3 -I "$here/render_flipbook.py" "$work/$name/cache" "$name" "$out" $smoke "$@"
