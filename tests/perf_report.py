"""Inspect Vibe Perf CSVs. Supports V1, V2 and the 15 shared scenarios."""
import argparse
import csv
import math
from pathlib import Path

COMMON = ("idle drums shots tape4 sampler_8s juno_note juno_chord juno_three "
          "dx7_note dx7_chord dx7_three mix mix_shots mix_fx mix_all").split()
EFFECTS = "no_sends drive crush tone echo reverb sweep dry_repeat".split()
SCENES = {"dry": "dry_repeat", "fx": "mix_fx", "all": "mix_all"}
VISUAL = [name + suffix for name in SCENES for suffix in ("_ui", "_3d")]
CONFIG = ("platform", "rate", "frames", "requested_cpu_pct", "core1_worker")


def load(path):
    rows = {}
    with path.open(encoding="utf-8-sig", newline="") as src:
        for row in csv.DictReader(src, strict=True):
            if None in row or None in row.values() or not row["core_report"]:
                raise ValueError(f"{path} has a truncated or malformed row")
            if not rows:
                first = row
                if first["suite"] not in ("1", "2") or first["platform"] not in ("host", "3ds"):
                    raise ValueError(f"{path} has an unsupported suite or platform")
                expected = COMMON[:]
                if first["suite"] == "2":
                    expected += EFFECTS
                    if first["platform"] == "3ds":
                        expected += VISUAL
            name = row["scenario"]
            # Early V1 builds used a different, short sampler score.
            # Permit it without comparing it with the eight-second chord.
            if name == "sampler" and first["suite"] == "1" and "sampler_8s" not in rows:
                expected[4] = "sampler"
            if name in rows or name not in expected or int(row["blocks"]) != 1536:
                raise ValueError(f"{path} has duplicate or incompatible rows")
            for field in CONFIG + ("suite", "deadline_us"):
                if row[field] != first[field]:
                    raise ValueError(f"{path} changes {field} mid-run")
            if not math.isfinite(float(row["mean_us"])) or float(row["mean_us"]) <= 0:
                raise ValueError(f"{path} has an invalid mean for {name}")
            rows[name] = row
    if not rows:
        raise ValueError(f"{path} has no completed scenarios")
    print(f"{path} (V{first['suite']}, {first['platform']}, {len(rows)}/{len(expected)} scenarios)")
    print(first["core_report"].split("|")[0])
    if len(rows) != len(expected):
        print("Incomplete run. Missing " + ", ".join(n for n in expected if n not in rows))
    return rows


def delta(rows, name, base, field):
    return float(rows[name][field]) - float(rows[base][field])


def breakdown(rows):
    if "idle" in rows:
        idle = rows["idle"]
        print("\nIdle stage means in us per block")
        for field in ("wait", "merge", "events", "split", "render0", "mixdown",
                      "transport_tape", "punch", "fx", "tail"):
            print(f"  {field:16} {idle[field + '_us']:>9}")
        print(f"  {'meter and scope':16} {idle['stats_us']:>9}  outside block timer")
    if "mix_shots" in rows:
        print("\nChange from mix_shots in us per block. Hook is inside mixdown.")
        print("case              total     mixdown       hook   master FX")
        for name in EFFECTS + ["mix_fx"]:
            if name not in rows:
                continue
            values = []
            for key in ("mean_us", "mixdown_us", "mixer_hook_us", "fx_us"):
                if float(rows[name][key]) < 0:
                    values.append(f"{'-':>10}")
                else:
                    values.append(f"{delta(rows, name, 'mix_shots', key):+10.2f}")
            print(f"{name:12}" + " ".join(values))
    if any(name in rows for name in VISUAL):
        print("\nGraphics change vs static display. FPS counts submitted frames.")
        print("case            vs             mean us    p99 us   late    dry    FPS")
        for scene, base in SCENES.items():
            for name in (scene + "_ui", scene + "_3d"):
                if name not in rows or base not in rows:
                    continue
                print(f"{name:15} {base:12} {delta(rows, name, base, 'mean_us'):+9.2f} "
                      f"{delta(rows, name, base, 'p99_us'):+9.2f} "
                      f"{delta(rows, name, base, 'over_budget'):+6.0f} "
                      f"{delta(rows, name, base, 'dry_edges'):+6.0f} {rows[name]['ui_fps']:>6}")


def report(current, baseline=None):
    first = next(iter(current.values()))
    v2 = first["suite"] == "2"
    if baseline:
        other = next(iter(baseline.values()))
        for field in CONFIG:
            if first[field] != other[field]:
                raise ValueError(f"{field} differs between runs")
        if first["suite"] != other["suite"]:
            print("Cross-version comparison on shared rows only. V2 adds timing probes.")
        elif set(current) != set(baseline):
            raise ValueError("Run coverage differs")
        if not set(current).intersection(baseline):
            raise ValueError("No common workloads")
    print("scenario       mean us    p95 us    p99 us    max us  late   dry  stalls" +
          ("   mean change" if baseline else ""))
    for name, row in current.items():
        dry = row["dry_edges"] if v2 else row["dsp_gaps"]
        change = ""
        if baseline and name in baseline:
            ratio = float(row["mean_us"]) / float(baseline[name]["mean_us"])
            change = f"{100 * (ratio - 1):+12.1f}%"
        print(f"{name:12} {row['mean_us']:>9} {row['p95_us']:>9} {row['p99_us']:>9} "
              f"{row['max_us']:>9} {row['over_budget']:>5} {dry if dry != '-1' else '-':>5} "
              f"{row['worker_stalls']:>7}{change}")
        if name != "idle" and float(row["level"]) == 0:
            print("  Warning: silent test")
        if name in VISUAL and int(row["ui_frames"]) == 0:
            print("  Warning: no UI frames submitted")
    if first["platform"] == "host":
        print("Host throughput only. No simulated DSP queue or real-time console scheduling.")
    elif v2:
        print("Dry counts callback transitions to an empty queue. Audible dropout count is unknown.")
    else:
        print("V1 dry counts legacy refill flags. They can overstate queue starvation.")
    if v2:
        breakdown(current)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("current", type=Path)
    cli.add_argument("--baseline", type=Path)
    args = cli.parse_args()
    try:
        report(load(args.current), load(args.baseline) if args.baseline else None)
    except (OSError, KeyError, ValueError, ZeroDivisionError, csv.Error) as exc:
        cli.error(str(exc))
