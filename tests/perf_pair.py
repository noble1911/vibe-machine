"""Compare two complete runs per build from the same 3DS or emulator (V3 to V7)."""
import argparse
import csv
import math
from pathlib import Path

from perf_report import ATTACKS, COMMON, CONFIG, EFFECTS, GROUPS, LAYERS, SUITES, VISUAL, load, weight_mean


CASES = COMMON + EFFECTS + VISUAL
FOCUS = ("juno_three", "dx7_three", "mix_all", "all_3d")


def read_runs(paths):
    runs = []
    labelled = None
    for i, path in enumerate(paths):
        rows = load(path, verbose=False)
        first = next(iter(rows.values()))
        if first["platform"] != "3ds" or first["suite"] not in SUITES[2:]:
            raise ValueError(f"{path} requires a V3 to V7 capture from a 3DS or emulator")
        missing = [name for name in CASES if name not in rows]
        if missing:
            raise ValueError(f"{path} incomplete, missing " + ", ".join(missing))
        if rows in runs:
            raise ValueError(f"{path} duplicates another capture")
        if i % 2 and first["suite"] != runs[-1]["idle"]["suite"]:
            raise ValueError(f"{path} changes suite within a pair")
        reference = runs[0]["idle"] if runs else first
        for name, row in rows.items():
            for key in CONFIG + ("deadline_us", "core_report"):
                if row[key] != reference[key]:
                    raise ValueError(f"{path} {name} differs in {key}")
            for count, total in (("over_budget", "blocks"), ("dry_callbacks", "callbacks"),
                                 ("pre_empty", "pre_checks")):
                if not 0 <= int(row[count]) <= int(row[total]) or int(row[total]) == 0:
                    raise ValueError(f"{path} {name} has invalid {count} or {total}")
            for key in ("worker_stalls", "min_ready", "ui_frames"):
                if int(row[key]) < 0:
                    raise ValueError(f"{path} {name} has invalid {key}")
            fields = ["level", "p99_us", "ui_fps"]
            if name in VISUAL and int(row["ui_frames"]) and first["suite"] != "3":
                fields.append("ui_bottom_ms")
            if int(first["suite"]) >= 7 and labelled and int(labelled[name]["suite"]) >= 7:
                for g in ATTACKS:
                    for field in ("blocks", "starts"):
                        key = f"{g}_{field}"
                        if row[key] != labelled[name][key]:
                            raise ValueError(f"{path} {name} differs in {key}")
            if first["suite"] != "3":
                for group in GROUPS:
                    key = group + "_blocks"
                    if labelled and row[key] != labelled[name][key]:
                        raise ValueError(f"{path} {name} differs in {key}")
                    fields.extend(group + suffix for suffix in ("_mean_us", "_events_us"))
            for key in fields:
                if not 0 <= float(row[key]) < math.inf:
                    raise ValueError(f"{path} {name} has invalid {key}")
        if first["suite"] != "3":
            labelled = rows
        runs.append(rows)
    return runs


def total(run, key):
    return sum(int(row[key]) for row in run.values())


def minimum_ready(run):
    return min(int(row["min_ready"]) for row in run.values())


def pair(group, value):
    return " / ".join(str(value(run)) for run in group)


def values(group, name, key, *, require=None):
    def get(run):
        row = run[name]
        if require and not int(row[require]):
            return "-"
        return row.get(key, "-")
    return pair(group, get)


def counts(group, key, denominator):
    def get(run):
        if key not in run["idle"]:
            return "-"
        return f"{total(run, key)} of {total(run, denominator)}"
    return pair(group, get)


def table(*cells):
    print("| " + " | ".join(cells) + " |")


def report(baseline, current):
    paths = baseline + current
    runs = read_runs(paths)
    old, new = runs[:2], runs[2:]
    config = runs[0]["idle"]
    print("# Vibe Perf comparison\n")
    print("Baseline runs", " / ".join(p.name for p in baseline))
    print("\nCurrent runs", " / ".join(p.name for p in current))
    print(f"\n{len(CASES)} scenarios per run at {config['rate']} Hz, "
          f"{config['frames']} frames, {config['deadline_us']} us per block.")
    print(f"Core 1 request {config['requested_cpu_pct']}%. Worker "
          f"{'enabled' if config['core1_worker'] == '1' else 'disabled'}.")
    print("Confirm the device and build labels separately. Timing probes vary by suite.\n")
    table("Measure", "Baseline", "Current")
    table("---", "---:", "---:")
    for label, key in (("Late blocks", "over_budget"), ("Worker stalls", "worker_stalls")):
        table(label, *(pair(group, lambda r: total(r, key)) for group in (old, new)))
    for label, key, denominator in (("Empty callbacks", "dry_callbacks", "callbacks"),
                                    ("Empty refill checks", "pre_empty", "pre_checks")):
        table(label, counts(old, key, denominator), counts(new, key, denominator))
    table("Minimum ready buffers", pair(old, minimum_ready), pair(new, minimum_ready))
    for g in GROUPS:
        table("Late " + g, *(counts(group, g + "_late", g + "_blocks") for group in (old, new)))
    before, after = (sum(total(r, "over_budget") for r in group) for group in (old, new))
    blocks = sum(total(r, "blocks") for r in new)
    print(f"\nLate blocks went from {before} to {after} across {blocks:,} blocks per build.")
    print("Queue observations cannot establish audible dropout counts.")

    print("\n## Audio by scenario\n")
    print("Includes both triple synths, the full mixes and every scenario with late blocks. "
          "Times are in us per block. A dash means the measurement is unavailable.\n")
    table("Scenario", "Old late", "New late", "Old p99", "New p99", "Old level", "New level")
    table("---", "---:", "---:", "---:", "---:", "---:", "---:")
    for name in CASES:
        if name in FOCUS or any(int(r[name]["over_budget"]) for r in runs):
            table(name, *(values(group, name, key) for key in ("over_budget", "p99_us", "level")
                          for group in (old, new)))
    if new[0]["idle"]["suite"] != "3":
        print("\n## Chord and mix timing\n")
        table("Scenario", "Group", "Old late", "New late", "Old mean", "New mean",
              "Old events", "New events", "New dispatch", "New apply")
        table("---", "---", *(["---:"] * 8))
        for name in FOCUS:
            for g in ("attack", "release"):
                table(name, g, *(values(group, name, g + key)
                                 for key in ("_late", "_mean_us", "_events_us") for group in (old, new)),
                      values(new, name, g + "_dispatch_us"), values(new, name, g + "_apply_us"))

    if int(new[0]["idle"]["suite"]) >= 5 and after:
        print("\n## Current stage means for late blocks only\n")
        table("Scenario", "Group", "Late blocks", "Dispatch", "Apply", "Core 0 render")
        table("---", "---", "---:", "---:", "---:", "---:")
        for name in CASES:
            for g in GROUPS:
                late = g + "_late"
                if any(int(run[name][late]) for run in new):
                    table(name, g, values(new, name, late),
                          *(values(new, name, late + key, require=late)
                            for key in ("_dispatch_us", "_apply_us", "_render0_us")))

    if int(new[0]["idle"]["suite"]) >= 7:
        print("\n## Current attack blocks by type\n")
        print("Starts and queued AMY deltas are means per block. Times in us.\n")
        table("Scenario", "Group", "Blocks", "Late", "Starts", "Queued", "Mean", "Dispatch", "Apply", "Render 0")
        table("---", "---", *(["---:"] * 8))
        for name in CASES:
            for g in ATTACKS:
                n = int(new[0][name][g + "_blocks"])
                if n:
                    table(name, g, str(n), values(new, name, g + "_late"),
                          *(pair(new, lambda r: f"{int(r[name][g + k]) / n:.2f}") for k in ("_starts", "_queued")),
                          *(values(new, name, g + k) for k in ("_mean_us", "_dispatch_us", "_apply_us", "_render0_us")))

    print("\n## Display\n")
    table("Scene", "Old FPS", "New FPS", "Old bottom ms", "New bottom ms", "New cached frames")
    table("---", "---:", "---:", "---:", "---:", "---:")
    for name in VISUAL:
        cache = " / ".join(f"{r[name]['ui_cache_frames']} of {r[name]['ui_frames']}"
                           if "ui_cache_frames" in r[name] else "-" for r in new)
        table(name, values(old, name, "ui_fps"), values(new, name, "ui_fps"),
              *(values(group, name, "ui_bottom_ms", require="ui_frames") for group in (old, new)), cache)

    if int(new[0]["idle"]["suite"]) >= 6:
        print("\n## Current top screen in ms per frame across both views\n")
        table("Scene", *LAYERS)
        table("---", *(["---:"] * len(LAYERS)))
        for name in VISUAL:
            table(name, *(values(new, name, "ui_" + k + "_ms", require="ui_frames") for k in LAYERS))
        print("\n## Current mean oscillator weights at note starts\n")
        table("Scenario", "On time core 0", "On time core 1", "Late core 0", "Late core 1")
        table("---", "---:", "---:", "---:", "---:")
        for name in FOCUS:
            table(name, *(pair(new, lambda r: weight_mean(r[name], core, late))
                          for late in (False, True) for core in (0, 1)))

    print("\n## Checks\n")
    print("Late counts are compared across both runs combined for each scenario and available event group. "
          "Timing and FPS flags require both current runs to be worse than both baseline runs. "
          "Small changes can be noise.\n")
    for finding in checks(paths, runs) or ["No regressions flagged by these checks"]:
        print(f"- {finding}.")


def checks(paths, runs):
    old, new = runs[:2], runs[2:]
    findings = []
    for path, run in zip(paths, runs):
        for name, row in run.items():
            if name != "idle" and not float(row["level"]):
                findings.append(f"{path.name} {name} was silent")
            if name in VISUAL and not int(row["ui_frames"]):
                findings.append(f"{path.name} {name} submitted no frames")
            elif name in VISUAL and row.get("ui_cache_frames", row["ui_frames"]) != row["ui_frames"]:
                findings.append(f"{path.name} {name} had frames without the MIX cache")
            for key in ("worker_stalls", "dry_callbacks", "pre_empty"):
                if int(row[key]):
                    findings.append(f"{path.name} {name} recorded {row[key]} {key}")
    if min(map(minimum_ready, new)) < min(map(minimum_ready, old)):
        findings.append("Minimum observed queue depth fell")
    # A falling total can hide a rise on note starts. read_runs checks
    # that block counts per group agree before comparing these counts.
    counts = ("over_budget",) + tuple(g + "_late" for g in GROUPS + ATTACKS)
    for key in counts + ("mean_us", "p99_us", "ui_fps", "ui_bottom_ms"):
        worse = []
        scenarios = VISUAL if key.startswith("ui_") else CASES
        for name in scenarios:
            if not all(key in run[name] for run in runs):
                continue
            if key == "ui_bottom_ms" and not all(int(run[name]["ui_frames"]) for run in runs):
                continue
            a, b, c, d = (float(run[name][key]) for run in runs)
            if key in counts:
                flag = c + d > a + b
            elif key == "ui_fps":
                flag = max(c, d) < min(a, b)
            else:
                flag = min(c, d) > max(a, b)
            if flag:
                worse.append(name)
        if worse:
            findings.append(("Lower " if key == "ui_fps" else "Higher ") + key + " in " + ", ".join(worse))
    return findings


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("current", type=Path, nargs=2)
    cli.add_argument("--baseline", type=Path, nargs=2, required=True)
    args = cli.parse_args()
    try:
        report(args.baseline, args.current)
    except (OSError, KeyError, ValueError, csv.Error) as exc:
        cli.error(str(exc))
