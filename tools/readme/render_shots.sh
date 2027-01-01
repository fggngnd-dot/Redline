#!/usr/bin/env bash
# Draws the README's screenshots from the shot lists in tools/readme/shots/*.txt
# and rewrites the hero image and the "How it looks now" gallery at the top of
# README.md. Every picture is a frame the game itself draws: never a reference
# frame, a photo or a generated image (tools/readme/check_images.py checks).
#
#   tools/readme/render_shots.sh BIN_DIR [JOBS] [SHARD/SHARDS]
#       draw the shots (only every SHARDS-th one, starting at SHARD, when given)
#   tools/readme/render_shots.sh --readme-only
#       just rewrite the hero + gallery from the .jpgs already drawn
#   tools/readme/render_shots.sh --list
#       print the shots, one "name|caption|args|options|section" line each
#
# Needs xvfb-run, ffmpeg and python3. Software OpenGL (Mesa llvmpipe):
# 1-5 minutes a shot. See docs/README-SHOTS.md for how to add a shot.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
out="$repo/docs/screenshots/latest"
mkdir -p "$out"

if [ "${1:-}" = "--list" ]; then
    exec python3 "$here/shots.py" list
fi

if [ "${1:-}" != "--readme-only" ]; then
    bin="$(cd "$1" && pwd)"
    jobs="${2:-2}"
    shard="${3:-0/1}"
    work="$(mktemp -d)"
    commit="$(git -C "$repo" rev-parse --short HEAD 2>/dev/null || echo unknown)"

    render() {
        local name="$1" args="$2" options="$3"
        local width=1280 at=6
        case ",$options," in *,hero,*) width=1600 ;; esac
        if [[ ",$options," =~ ,at=([0-9]+), ]]; then at="${BASH_REMATCH[1]}"; fi
        local game=RedlineSandbox
        case ",$options," in *,time,*) game=RedlineTimeTravel ;; esac
        local skip="--skip-menu"
        case " $args " in *" --menu "*) skip="" ;; esac
        # shellcheck disable=SC2086
        (cd "$bin" && timeout 1500 xvfb-run -a -s "-screen 0 1600x900x24" env LIBGL_ALWAYS_SOFTWARE=1 \
            "./$game" $skip --mute --noradio --novsync --fresh --frames $((at + 2)) --screenshot-at "$at" "$work/$name.bmp" \
            --textures 1024 $args > "$work/$name.log" 2>&1) || true
        if [ -s "$work/$name.bmp" ]; then
            ffmpeg -v quiet -y -i "$work/$name.bmp" -vf "scale=$width:-2" -q:v 3 "$work/$name.jpg"
            python3 "$here/shots.py" stamp "$work/$name.jpg" "$out/$name.jpg" "$name" "$commit"
            echo "drew $name"
        else
            echo "::warning::$name: no frame (log follows)"; tail -20 "$work/$name.log"
        fi
    }

    running=0
    while IFS='|' read -r name caption args options section; do
        render "$name" "$args" "$options" < /dev/null &
        running=$((running + 1))
        if [ "$running" -ge "$jobs" ]; then wait -n || true; running=$((running - 1)); fi
    done < <(python3 "$here/shots.py" list --shard "$shard")
    wait
fi

python3 "$here/shots.py" readme
