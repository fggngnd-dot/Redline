#!/usr/bin/env python3
"""Writes assets/props/street-props.tsv: every file the game fetches from vvslov's props project.

    python3 tools/props/make_manifest.py PATH/TO/Redline-Environment-Props

The props live in the private repository Redline-Environment-Props (folder street-props/). The game
uses the pieces listed in assets/props/street-pieces.txt, in the states named on its `states` line.
For each piece and state this lists its .gltf, the .bin files and images the .gltf names (the images
are mostly shared sets in street-props/_shared/), and the piece's .parts.txt and .json, each with its
size and SHA-256. cmake/PropPacks.cmake fetches exactly these files, from the commit named on the
first line, into bin/assets/street-props/ (same layout, so the .gltf files' ../../_shared/ paths work).

Checks on the way: every piece on the list exists, every file a .gltf names is there, and no image is
outside street-props/. Exit 1 with the reasons if not.
"""
import hashlib
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
LIST = os.path.join(REPO, "assets", "props", "street-pieces.txt")
OUT = os.path.join(REPO, "assets", "props", "street-props.tsv")


def read_list():
    states, pieces = ["new"], []
    with open(LIST, encoding="utf-8") as f:
        for line in f:
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            if line.startswith("states "):
                states = line.split()[1:]
            else:
                pieces.append(line)
    return states, pieces


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    src = os.path.abspath(sys.argv[1])
    root = os.path.join(src, "street-props")
    if not os.path.isdir(root):
        print(f"{src} has no street-props/ folder")
        return 1
    commit = subprocess.run(["git", "-C", src, "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
    if len(commit) != 40:
        print("not a git checkout (the manifest pins a commit)")
        return 1
    states, pieces = read_list()
    suffix = {"new": "", "worn": "_worn", "derelict": "_derelict"}
    files, problems = set(), []
    for piece in pieces:
        folder = os.path.join(root, piece)
        name = os.path.basename(piece)
        if not os.path.isdir(folder):
            problems.append(f"{piece}: no such piece")
            continue
        for extra in (f"{name}.parts.txt", f"{name}.json"):
            if os.path.exists(os.path.join(folder, extra)):
                files.add(os.path.join(piece, extra))
        for state in states:
            gltf = os.path.join(folder, name + suffix[state] + ".gltf")
            if not os.path.exists(gltf):
                if state == "new":
                    problems.append(f"{piece}: no {os.path.basename(gltf)}")
                continue  # (a piece without a worn state just uses its new one)
            files.add(os.path.relpath(gltf, root))
            with open(gltf, encoding="utf-8") as f:
                doc = json.load(f)
            uris = [b.get("uri") for b in doc.get("buffers", [])] + [i.get("uri") for i in doc.get("images", [])]
            for uri in uris:
                if not uri or uri.startswith("data:"):
                    continue
                target = os.path.normpath(os.path.join(folder, uri.replace("%20", " ")))
                rel = os.path.relpath(target, root)
                if rel.startswith(".."):
                    problems.append(f"{piece}: {uri} is outside street-props/")
                elif not os.path.exists(target):
                    problems.append(f"{piece}: {uri} is missing")
                else:
                    files.add(rel)
    if problems:
        print("\n".join(problems))
        return 1
    total = 0
    lines = [f"# commit {commit}",
             "# street-props/<path>  bytes  sha256 (written by tools/props/make_manifest.py from assets/props/street-pieces.txt)"]
    for rel in sorted(files, key=lambda p: p.replace(os.sep, "/")):
        path = os.path.join(root, rel)
        size = os.path.getsize(path)
        total += size
        lines.append(f"{rel.replace(os.sep, '/')}\t{size}\t{sha256(path)}")
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print(f"{len(pieces)} pieces in {len(states)} state(s): {len(files)} files, {total / 1e6:.0f} MB -> {os.path.relpath(OUT, REPO)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
