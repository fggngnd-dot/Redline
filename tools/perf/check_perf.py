#!/usr/bin/env python3
"""Frame-time regression check for Redline's benchmark runs.

Every CI run (and 9-benchmark.bat on a real PC) writes <report>.json next to
the text report from `RedlineSandbox --bench <report>`. This compares those
numbers with tools/perf/baseline.json, scene by scene (the scene is the
report's --bench-label), and fails when a change made the game heavier.

Two kinds of numbers, checked differently:

  * Work counters (draw calls, triangles, shadow triangles, meshes drawn...):
    the same scene draws the same things on every machine, so these are
    checked tightly. They catch "this change doubled the shadow casters" even
    on CI's software renderers, where frame times mean nothing.
  * CPU times per section (simulation, draw list, occlusion...): measured on
    shared CI machines, so they are noisy (the same run twice differs by up to
    2x per section there). They only warn, unless --fail-on-cpu is given (for
    a quiet machine of your own); a section must get both much slower in
    proportion and slower by a real number of ms.
    GPU-bound times (render, present, gpu wait) are left out: on CI the GPU
    is a software renderer.

Exit code 0 = fine (warnings allowed), 1 = a regression, 2 = bad input.

  check_perf.py report.json [more.json ...]          check against the baseline
  check_perf.py --update report.json [...]           write these as the new baseline
  check_perf.py --baseline other.json report.json    use another baseline file

On GitHub Actions the result also goes to the job summary as a table, and
each problem becomes an annotation.
"""
import argparse
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_BASELINE = os.path.join(HERE, "baseline.json")
DEFAULT_MEMORY_BUDGET = os.path.join(HERE, "memory_budget.json")

# Work counters: (key, warn above, fail above) as ratios of the baseline.
COUNTERS = [
    ("draw_calls", 1.10, 1.25),
    ("triangles", 1.10, 1.25),
    ("shadow_triangles", 1.10, 1.25),
    ("probe_triangles", 1.15, 1.35),
    ("drawn", 1.10, 1.25),
    ("submitted", 1.15, 1.40),
    ("batches", 1.15, 1.40),
]
# Counters that only matter when they appear at all (baseline 0 -> any is news).
FIRST_USE = [
    ("meshes_uploaded", 1.50, 3.00),
]
# CPU sections never compared (GPU-bound or waiting, meaningless on CI).
CPU_SKIP = {"render", "present", "gpu wait", "area preload"}
# A CPU section regresses only if it is this much slower in proportion...
CPU_WARN_RATIO, CPU_FAIL_RATIO = 1.35, 1.80
# ...and by at least this many ms (tiny sections jitter by whole multiples).
CPU_WARN_MS, CPU_FAIL_MS = 0.4, 1.0
# The whole CPU frame (sum of the compared sections).
CPU_TOTAL_WARN, CPU_TOTAL_FAIL = 1.25, 1.50


def load(path):
    try:
        with open(path, encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError) as e:
        print(f"::error::Could not read {path}: {e}")
        sys.exit(2)


def scene_key(report):
    # The label names the scene; the renderer is part of it (GL and D3D12 draw differently).
    return f"{report.get('label', 'unnamed scene')} [{report.get('renderer', '?')}]"


def cpu_sections(report):
    return {k: float(v) for k, v in report.get("cpu_ms", {}).items() if k not in CPU_SKIP}


def compare(name, base, cur, fail_on_cpu=False):
    """Returns rows (metric, baseline, now, change, verdict) and the worst verdict."""
    rows, worst = [], "ok"
    order = {"ok": 0, "better": 0, "new": 0, "warn": 1, "FAIL": 2}

    def verdict(v):
        nonlocal worst
        if order[v] > order[worst]:
            worst = v
        return v

    def ratio_row(metric, b, c, warn, fail, unit=""):
        if b <= 0:
            v = "new" if c > 0 else "ok"
            rows.append((metric, f"{b:g}{unit}", f"{c:g}{unit}", "", verdict(v)))
            return
        r = c / b
        v = "FAIL" if r > fail else "warn" if r > warn else "better" if r < 0.9 else "ok"
        rows.append((metric, f"{b:,.0f}{unit}", f"{c:,.0f}{unit}", f"{(r - 1) * 100:+.1f}%", verdict(v)))

    for key, warn, fail in COUNTERS + FIRST_USE:
        if key in base or key in cur:
            ratio_row(key, float(base.get(key, 0)), float(cur.get(key, 0)), warn, fail)

    bs, cs = cpu_sections(base), cpu_sections(cur)
    for sec in sorted(set(bs) | set(cs)):
        b, c = bs.get(sec, 0.0), cs.get(sec, 0.0)
        if b <= 0.0 and c < CPU_WARN_MS:
            continue
        r = c / b if b > 0 else float("inf")
        d = c - b
        if r > CPU_FAIL_RATIO and d > CPU_FAIL_MS:
            v = "FAIL" if fail_on_cpu else "warn"
        elif r > CPU_WARN_RATIO and d > CPU_WARN_MS:
            v = "warn"
        elif b > 0 and r < 0.8 and -d > CPU_WARN_MS:
            v = "better"
        else:
            v = "ok"
        change = f"{(r - 1) * 100:+.0f}%" if b > 0 else "new"
        rows.append((f"cpu: {sec}", f"{b:.2f} ms", f"{c:.2f} ms", change, verdict(v)))
    # Laps inside other sections ("dl: ..." in the draw list, "sim: ..." in
    # the simulation) are shown above but not added again into the total.
    def top(sections):
        return sum(v for k, v in sections.items() if not k.startswith(("dl: ", "sim: ")))
    bt, ct = top(bs), top(cs)
    if bt > 0:
        r = ct / bt
        v = ("FAIL" if fail_on_cpu else "warn") if r > CPU_TOTAL_FAIL and ct - bt > CPU_FAIL_MS else "warn" if r > CPU_TOTAL_WARN and ct - bt > CPU_WARN_MS else "ok"
        rows.append(("cpu: all compared sections", f"{bt:.2f} ms", f"{ct:.2f} ms", f"{(r - 1) * 100:+.0f}%", verdict(v)))

    # Hitches during the measured frames (after warm-up): any new one is news.
    for key in ("hitches_50ms", "hitches_100ms"):
        if key in base and key in cur and cur.get("renderer") != "OpenGL" and "WARP" not in str(cur.get("gpu", "")):
            # Only meaningful on real hardware (software renderers take seconds a frame).
            b, c = int(base[key]), int(cur[key])
            rows.append((key, str(b), str(c), f"{c - b:+d}", verdict("warn" if c > b else "ok")))
    return rows, worst


def summary_table(name, rows):
    out = [f"### {name}", "", "| metric | baseline | now | change | |", "|---|---:|---:|---:|---|"]
    icons = {"ok": "", "better": "faster", "new": "new", "warn": "warning", "FAIL": "**REGRESSION**"}
    for m, b, c, ch, v in rows:
        out.append(f"| {m} | {b} | {c} | {ch} | {icons[v]} |")
    return "\n".join(out) + "\n"


def software_gpu(report):
    gpu = str(report.get("gpu", ""))
    return report.get("renderer") == "OpenGL" or any(w in gpu for w in ("WARP", "Basic Render", "llvmpipe", "softpipe"))


def check_memory(report, budget):
    """Absolute memory budgets (tools/perf/memory_budget.json), with or without a baseline.
    Returns rows (metric, budget, now, share, verdict) and the worst verdict."""
    rows, worst = [], "ok"
    for key, rule in budget.get("limits", {}).items():
        if key not in report:
            continue
        if rule.get("real_gpu_only") and software_gpu(report):
            continue
        now = float(report[key])
        if now <= 0:
            continue
        warn, fail = float(rule.get("warn", rule["fail"])), float(rule["fail"])
        v = "FAIL" if now > fail else "warn" if now > warn else "ok"
        if v == "FAIL" or (v == "warn" and worst == "ok"):
            worst = v
        rows.append((key, f"{fail:,.0f} MB", f"{now:,.0f} MB", f"{now / fail * 100:.0f}%", v))
    return rows, worst


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("reports", nargs="+", help="benchmark JSON files (<report>.json)")
    ap.add_argument("--baseline", default=DEFAULT_BASELINE)
    ap.add_argument("--memory-budget", default=DEFAULT_MEMORY_BUDGET)
    ap.add_argument("--update", action="store_true", help="store these reports as the baseline for their scenes")
    ap.add_argument("--warn-only", action="store_true", help="never fail")
    ap.add_argument("--fail-on-cpu", action="store_true", help="CPU time regressions fail too (quiet machines only)")
    args = ap.parse_args()

    reports = [load(p) for p in args.reports]
    baseline = {}
    if os.path.exists(args.baseline):
        baseline = load(args.baseline)
    scenes = baseline.setdefault("scenes", {})

    if args.update:
        for rep in reports:
            keep = {k: rep[k] for k in rep if k not in ("frame_ms_avg", "frame_ms_median", "frame_ms_p99", "frame_ms_max",
                                                        "fps_1pct_low", "fps_0p1pct_low", "gpu_ms_avg", "vram_mb",
                                                        "vram_system_mb", "vram_total_mb", "mesh_mb")}
            scenes[scene_key(rep)] = keep
            print(f"Baseline for {scene_key(rep)} updated")
        baseline["about"] = ("Work counters and CPU section times per benchmark scene, from CI. "
                             "Regenerate with tools/perf/check_perf.py --update <report>.json after an intended change.")
        with open(args.baseline, "w", encoding="utf-8") as f:
            json.dump(baseline, f, indent=2, sort_keys=True)
            f.write("\n")
        return 0

    summary = ["## Frame-time regression check", ""]
    failed = False
    memory = load(args.memory_budget) if os.path.exists(args.memory_budget) else {}
    for path, rep in zip(args.reports, reports):
        key = scene_key(rep)
        # The memory budget first: it holds with or without a baseline.
        mrows, mworst = check_memory(rep, memory)
        for m, b, c, ch, v in mrows:
            print(f"  memory {m:25} budget {b:>10} now {c:>10} ({ch})  {v}")
            if v == "FAIL":
                print(f"::error title=Over the memory budget ({key})::{m}: {c}, budget {b} (tools/perf/memory_budget.json)")
            elif v == "warn":
                print(f"::warning title=Near the memory budget ({key})::{m}: {c}, budget {b}")
        failed |= mworst == "FAIL"
        if mrows:
            summary.append(summary_table(f"{key}: memory budget", mrows))
        base = scenes.get(key)
        if base is None:
            print(f"::warning::No baseline for scene '{key}' yet: add it with check_perf.py --update {path}")
            summary.append(f"### {key}\n\nNo baseline yet.\n")
            continue
        rows, worst = compare(key, base, rep, args.fail_on_cpu)
        print(f"== {key}: {worst}")
        for m, b, c, ch, v in rows:
            print(f"  {m:32} {b:>14} {c:>14} {ch:>8}  {v}")
            if v == "FAIL":
                print(f"::error title=Perf regression ({key})::{m}: {b} -> {c} ({ch})")
            elif v == "warn":
                print(f"::warning title=Perf ({key})::{m}: {b} -> {c} ({ch})")
        failed |= worst == "FAIL"
        summary.append(summary_table(key, rows))
    out = os.environ.get("GITHUB_STEP_SUMMARY")
    if out:
        with open(out, "a", encoding="utf-8") as f:
            f.write("\n".join(summary) + "\n")
    if failed and not args.warn_only:
        print("A benchmark scene got heavier than its baseline or went over its memory budget. If that is intended "
              "(new content), update tools/perf/baseline.json with check_perf.py --update and say so in the PR; a memory "
              "budget (tools/perf/memory_budget.json) is raised only on purpose, never to make a run pass.")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
