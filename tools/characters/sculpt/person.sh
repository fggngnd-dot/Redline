#!/bin/bash
# person.sh NAME WORKDIR [step ...]: one of the street's people (people.py), from the base sculpts build.sh left in WORKDIR.
#   steps: derive (face and mesh), maps (skin of face and scalp), pack (what the game loads); all when none are named
set -eo pipefail
who=${1:?a name from people.py}; work=${2:?the folder with the base sculpts}; shift 2; [ $# -gt 0 ] || set -- derive maps pack
here=$(cd "$(dirname "$0")" && pwd); O=$(cd "$work" && (pwd -W 2>/dev/null || pwd)); B=${BLENDER_DIR:-/c/Program Files/Blender Foundation/Blender 5.3}; py=$(ls "$B"/5.*/python/bin/python* | head -1); cd "$here"
export REDLINE_PERSON=$who PYTHONDONTWRITEBYTECODE=1; base=$("$py" -c "import person; print(person.BASE)" | tr -d '\r'); export WARDROBE_OF=${WARDROBE_OF:-$([ "$base" = teo ] && echo teo2 || echo mara)}
dest=$(cd ../../../assets/characters && (pwd -W 2>/dev/null || pwd))/$who; mkdir -p "$dest" "$work/$who-maps"
for step; do case $step in
    derive) "$py" derive.py "$O" ;;
    maps)   CHARTS=${CHARTS:-$("$py" -c "import person; print('face' if person.WHO.get('scalp') else 'face,scalp')" | tr -d '\r')} "$B/blender" -b --factory-startup --python-use-system-env --python-exit-code 1 --python-expr "import sys, runpy; sys.path.insert(0, '.'); sys.argv = ['skinmaps.py'] + sys.argv[sys.argv.index('--') + 1:]; runpy.run_path('skinmaps.py', run_name='__main__')" -- "$O/$who-head.npz" "$O/$who-body.npz" "$O/$who-mesh.npz" "$O/$who-maps" ${SKIN:-2048} ;;
    pack)   "$B/blender" -b --factory-startup --python-use-system-env --python-exit-code 1 -P pack.py -- "$O/$who-head.npz" "$O/$who-body.npz" "$O/$who-mesh.npz" "$O/$who-maps" "$dest" "$O/${WARDROBE:-$base-wardrobe}.npz" ;;
    *) echo "no step called $step"; exit 2 ;;
esac; done
