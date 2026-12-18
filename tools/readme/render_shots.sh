#!/usr/bin/env bash
# Draws the README's current-look screenshots (tools/readme/shots.txt) and
# rewrites the "How it looks now" gallery at the top of README.md.
#   tools/readme/render_shots.sh BIN_DIR [JOBS]
#   tools/readme/render_shots.sh --readme-only   (just rewrite the gallery from the .jpgs there)
# Needs xvfb-run and ffmpeg. Software OpenGL (Mesa llvmpipe): ~3-5 min a shot.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
out="$repo/docs/screenshots/latest"
mkdir -p "$out"
if [ "${1:-}" != "--readme-only" ]; then
bin="$(cd "$1" && pwd)"
jobs="${2:-2}"
work="$(mktemp -d)"

render() {
    local name="$1" args="$2"
    # shellcheck disable=SC2086
    (cd "$bin" && timeout 1200 xvfb-run -a -s "-screen 0 1600x900x24" env LIBGL_ALWAYS_SOFTWARE=1 \
        ./RedlineSandbox --skip-menu --mute --noradio --novsync --frames 8 --screenshot-at 6 "$work/$name.bmp" \
        --textures 1024 $args > "$work/$name.log" 2>&1) || true
    if [ -s "$work/$name.bmp" ]; then
        ffmpeg -v quiet -y -i "$work/$name.bmp" -vf scale=1280:-2 -q:v 3 "$out/$name.jpg"
        echo "drew $name"
    else
        echo "::warning::$name: no frame (log follows)"; tail -20 "$work/$name.log"
    fi
}

trim() { local v="$1"; v="${v#"${v%%[![:space:]]*}"}"; echo "${v%"${v##*[![:space:]]}"}"; }
running=0
while IFS='|' read -r name caption args; do
    name="$(trim "$name")"
    if [ -z "$name" ] || [ "${name:0:1}" = "#" ]; then continue; fi
    render "$name" "$(trim "$args")" < /dev/null &
    running=$((running + 1))
    if [ "$running" -ge "$jobs" ]; then wait -n || true; running=$((running - 1)); fi
done < "$here/shots.txt"
wait
fi

# The gallery between the markers in README.md: two shots a row.
python3 - "$repo" <<'PY'
import os, sys, datetime
repo = sys.argv[1]
rows = []
for line in open(os.path.join(repo, 'tools/readme/shots.txt')):
    if not line.strip() or line.startswith('#'):
        continue
    name, caption, _ = [x.strip() for x in line.split('|', 2)]
    if os.path.exists(os.path.join(repo, 'docs/screenshots/latest', name + '.jpg')):
        rows.append((name, caption))
cells = [f'<td width="50%"><img src="docs/screenshots/latest/{n}.jpg" alt="{c}"><br><sub>{c}</sub></td>' for n, c in rows]
table = '<table>\n' + '\n'.join('<tr>' + ''.join(cells[i:i + 2]) + '</tr>' for i in range(0, len(cells), 2)) + '\n</table>'
stamp = datetime.datetime.now(datetime.timezone.utc).strftime('%Y-%m-%d')
block = ('<!-- latest-shots:start (written by tools/readme/render_shots.sh) -->\n'
         f'## How it looks now\n\nDrawn on {stamp} by the README shots job (Linux, software OpenGL), redrawn every day from the latest `main`.\n\n'
         + table + '\n<!-- latest-shots:end -->')
p = os.path.join(repo, 'README.md')
s = open(p).read()
a, b = s.find('<!-- latest-shots:start'), s.find('<!-- latest-shots:end -->')
if a >= 0 and b > a:
    s = s[:a] + block + s[b + len('<!-- latest-shots:end -->'):]
else:  # first time: right under the title
    s = s.replace('\n', '\n\n' + block + '\n', 1)
open(p, 'w').write(s)
PY
