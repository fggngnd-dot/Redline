#!/usr/bin/env python3
"""Per-system CPU budgets for the simulation (tests/SimBudgetChecks.cpp).

RedlineSimBudgetChecks runs fixed headless scenes (downtown at noon on foot,
driving the same street, the 17:30 rush) and times every "sim: ..." profiler
section per 60 Hz step. It fails when a section is over its budget in
tools/perf/sim_budget.json, and writes every number to
sim-budget-result.json next to the program.

A budget is a measured average times a headroom factor (default 4x, at least
0.1 ms): shared CI runners vary about 2x, so the budget catches a system that
became several times slower (an accidental O(n^2), a cache that stopped
working), not a few percent.

  check_sim_budget.py --update sim-budget-result.json [--headroom 4]
      write tools/perf/sim_budget.json from a run
  check_sim_budget.py sim-budget-result.json
      show each section against its budget (the checks program does the same)
"""
import argparse
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
BUDGET = os.path.join(HERE, "sim_budget.json")
COUNTS = ("people", "cars")  # scene sizes in the result, not timings


def load(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def update(result, headroom, floor):
    out = {"_comment": "Per-step CPU budgets (ms) for RedlineSimBudgetChecks, %gx a Linux CI run's average, at least "
                       "%g ms. Regenerate: python3 tools/perf/check_sim_budget.py --update sim-budget-result.json"
                       % (headroom, floor)}
    for scene, values in result.items():
        out[scene] = {k: round(max(v * headroom, floor), 3) for k, v in sorted(values.items()) if k not in COUNTS}
    with open(BUDGET, "w", encoding="utf-8") as f:
        json.dump(out, f, indent=2)
        f.write("\n")
    print("wrote", BUDGET)


def check(result):
    budgets = load(BUDGET)
    bad = 0
    for scene, values in result.items():
        b = budgets.get(scene, {})
        print("==", scene, "(%s people, %s cars)" % (values.get("people", "?"), values.get("cars", "?")))
        for k, v in sorted(values.items(), key=lambda kv: -kv[1] if kv[0] not in COUNTS else 0):
            if k in COUNTS:
                continue
            limit = b.get(k)
            state = "no budget" if limit is None else ("OVER" if v > limit else "ok")
            bad += state == "OVER"
            print("  %-24s %8.3f ms  budget %s  %s" % (k, v, "-" if limit is None else "%.3f" % limit, state))
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("result")
    ap.add_argument("--update", action="store_true")
    ap.add_argument("--headroom", type=float, default=4.0)
    ap.add_argument("--floor", type=float, default=0.1)
    a = ap.parse_args()
    result = load(a.result)
    if a.update:
        update(result, a.headroom, a.floor)
        return 0
    return check(result)


if __name__ == "__main__":
    sys.exit(main())
