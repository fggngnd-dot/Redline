#!/usr/bin/env python3
"""Fails a pull request that makes the perf baseline (tools/perf/baseline.json) much heavier
without saying why.

check_perf.py compares every run with the baseline, so a PR that also rewrites the baseline
(check_perf.py --update) passes however much heavier it made the game. That is how Teo's new
body (PR 327, 12-25) doubled the street's triangles with CI green. This compares the PR's
baseline with its base branch's: any work counter that grows by more than 10% in any scene
fails, unless the PR description has a line starting "Perf baseline:" that says why (what got
heavier, and why it's worth it).

  check_baseline_change.py OLD.json NEW.json      (PR body in $PR_BODY)
"""
import json
import os
import sys

LIMIT = 1.10
COUNTERS = ["draw_calls", "triangles", "shadow_triangles", "probe_triangles", "drawn", "submitted", "batches"]


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    try:
        old = json.load(open(sys.argv[1]))["scenes"]
    except (OSError, ValueError, KeyError):
        print("No baseline on the base branch: nothing to compare.")
        return 0
    new = json.load(open(sys.argv[2]))["scenes"]
    grown = []
    for scene, n in sorted(new.items()):
        o = old.get(scene)
        if not o:
            continue
        for key in COUNTERS:
            a, b = o.get(key), n.get(key)
            if not a or b is None:
                continue
            if b > a * LIMIT:
                grown.append(f"{scene}: {key} {a:,.0f} -> {b:,.0f} (+{(b / a - 1) * 100:.0f}%)")
    if not grown:
        print("The perf baseline grew by no more than 10% anywhere.")
        return 0
    reason = [l.strip() for l in os.environ.get("PR_BODY", "").splitlines()
              if l.strip().lower().lstrip("*_- ").startswith("perf baseline:")]
    print("This pull request raises the perf baseline by more than 10%:")
    for g in grown:
        print("  " + g)
    if reason:
        print("Explained in the description:")
        for r in reason:
            print("  " + r)
        return 0
    for g in grown:
        print(f"::error file=tools/perf/baseline.json::Baseline raised by more than 10%: {g}")
    print('Make it lighter, or add a line starting "Perf baseline:" to the PR description saying what got '
          "heavier and why it's worth it (editing the description re-runs this check).")
    return 1


if __name__ == "__main__":
    sys.exit(main())
