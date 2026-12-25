#!/bin/bash
# build.sh PERSON WORKDIR [step ...]: everything one person is made of, from the sculpt to the files the game loads.
#   PERSON   teo or mara          WORKDIR  where the big in-between files go (about 500 MB; none of it belongs in git)
#   steps    head body shoes mesh weights maps clothes wardrobe pack (all of them, in this order, when none are named)
# Needs Blender 5.3 (BLENDER_DIR) and scipy, Pillow and scikit-image where PYTHONPATH finds them.
set -eo pipefail
who=${1:?teo or mara}; work=${2:?a folder for the big files}; shift 2; [ $# -gt 0 ] || set -- head body shoes mesh weights maps clothes wardrobe pack
here=$(cd "$(dirname "$0")" && pwd); mkdir -p "$work/$who-maps"; O=$(cd "$work" && (pwd -W 2>/dev/null || pwd))/$who
B=${BLENDER_DIR:-/c/Program Files/Blender Foundation/Blender 5.3}; py=$(ls "$B"/5.*/python/bin/python* | head -1); cd "$here"
if [ "$who" = teo ]; then unset REDLINE_PERSON; pack=teo2; else export REDLINE_PERSON=$who; pack=$who; fi
export PYTHONDONTWRITEBYTECODE=1; dest=$(cd ../../../assets/characters && (pwd -W 2>/dev/null || pwd))/$pack; mkdir -p "$dest"
blender() { "$B/blender" -b --factory-startup --python-use-system-env --python-exit-code 1 -P "$@"; }
for step; do
    echo "== $who: $step"
    case $step in
        head)     "$py" head.py "$O-head.npz" ${HEAD_GRID:-0.6} ;;
        body)     "$py" body.py "$O-body.npz" 0.8 "$O-head.npz" ;;
        shoes)    "$py" shoes.py "$O-shoes.npz" ${SHOE_GRID:-1} ;;
        mesh)     blender gamemesh.py -- "$O-head.npz" "$O-body.npz" "$O-mesh.npz" ;;
        weights)  WEIGHTS_ONLY=1 blender pack.py -- "$O-head.npz" "$O-body.npz" "$O-mesh.npz" "$O-maps" "$dest" ;;
        maps)     "$B/blender" -b --factory-startup --python-use-system-env --python-exit-code 1 --python-expr "import sys, runpy; sys.path.insert(0, '.'); sys.argv = ['skinmaps.py'] + sys.argv[sys.argv.index('--') + 1:]; runpy.run_path('skinmaps.py', run_name='__main__')" -- "$O-head.npz" "$O-body.npz" "$O-mesh.npz" "$O-maps" 2048 ;;
        clothes)  blender clothes.py -- "$O-mesh.npz" "$O-clothes.npz" jeans,tee,bomber "$O-shoes.npz" ;;
        wardrobe) blender wardrobe.py -- "$O-mesh.npz" "$O-clothes.npz" "$O-shoes.npz" "$O-wardrobe.npz" 2048 ;;
        pack)     blender pack.py -- "$O-head.npz" "$O-body.npz" "$O-mesh.npz" "$O-maps" "$dest" "$O-wardrobe.npz" ;;
        *)        echo "no step called $step"; exit 2 ;;
    esac
done
